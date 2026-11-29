#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "memory.h"
#include "table.h"
#include "vm.h"

#ifdef DEBUG_LOG_GC
#include <stdio.h>
#include "debug.h"
#endif

#define GC_HEAP_GROW_FACTOR 2
#define BLOCK_SIZE (64 * 1024)
#define ALIGNMENT 8


// block-structured bump allocator

typedef struct Block {
  struct Block* next;
  uint8_t* memory;
  size_t used;
  size_t capacity;
} Block;

typedef struct {
  Block* first;
  Block* last;
} Space;

static Space heap;      // where the mutator allocates
static Space toSpace;   // only live during collectGarbage()

static size_t alignUp(size_t n) {
  return (n + ALIGNMENT - 1) & ~(size_t)(ALIGNMENT - 1);
}

static Block* newBlock(size_t capacity) {
  Block* block = (Block*)malloc(sizeof(Block));
  if (block == NULL) exit(1);
  block->memory = (uint8_t*)malloc(capacity);
  if (block->memory == NULL) exit(1);
  block->next = NULL;
  block->used = 0;
  block->capacity = capacity;
  return block;
}

static void* spaceAllocate(Space* space, size_t size) {
  size = alignUp(size);
  Block* block = space->last;
  if (block == NULL || block->used + size > block->capacity) {
    block = newBlock(size > BLOCK_SIZE ? size : BLOCK_SIZE);
    if (space->last == NULL) space->first = block;
    else space->last->next = block;
    space->last = block;
  }
  void* result = block->memory + block->used;
  block->used += size;
  return result;
}

static size_t spaceUsed(Space* space) {
  size_t total = 0;
  for (Block* b = space->first; b != NULL; b = b->next) total += b->used;
  return total;
}

// per-type helpers

static size_t objectSize(Obj* object) {
  switch (object->type) {
    case OBJ_CLOSURE:  return sizeof(ObjClosure);
    case OBJ_FUNCTION: return sizeof(ObjFunction);
    case OBJ_NATIVE:   return sizeof(ObjNative);
    case OBJ_STRING:   return sizeof(ObjString);
    case OBJ_UPVALUE:  return sizeof(ObjUpvalue);
  }
  return 0;
}

// frees only the malloc side allocations, not the object itself
static void finalizeObject(Obj* object) {
  switch (object->type) {
    case OBJ_CLOSURE: {
      ObjClosure* closure = (ObjClosure*)object;
      FREE_ARRAY(ObjUpvalue*, closure->upvalues, closure->upvalueCount);
      break;
    }
    case OBJ_FUNCTION:
      freeChunk(&((ObjFunction*)object)->chunk);
      break;
    case OBJ_STRING: {
      ObjString* string = (ObjString*)object;
      FREE_ARRAY(char, string->chars, string->length + 1);
      break;
    }
    case OBJ_NATIVE:
    case OBJ_UPVALUE:
      break;
  }
}

// mutator-facing allocation

void* heapAllocate(size_t size) {
  vm.bytesAllocated += alignUp(size);
  if (vm.bytesAllocated > vm.nextGC) vm.gcPending = true;
#ifdef DEBUG_STRESS_GC
  vm.gcPending = true;
#endif
  return spaceAllocate(&heap, size);
}

void* reallocate(void* pointer, size_t oldSize, size_t newSize) {
  vm.bytesAllocated += newSize - oldSize;

  if (newSize > oldSize) {
#ifdef DEBUG_STRESS_GC
    vm.gcPending = true;
#endif
    if (vm.bytesAllocated > vm.nextGC) vm.gcPending = true;
  }

  if (newSize == 0) {
    free(pointer);
    return NULL;
  }
  void* result = realloc(pointer, newSize);
  if (result == NULL) exit(1);
  return result;
}

// Cheney garbage collector

// copy "from" into toSpace once and return its new address
static Obj* evacuate(Obj* from) {
  if (from == NULL) return NULL;
  if (from->forward != NULL) return from->forward;

  size_t size = objectSize(from);
  Obj* to = (Obj*)spaceAllocate(&toSpace, size);
  vm.bytesAllocated += alignUp(size);
  memcpy(to, from, size);
  to->forward = NULL;
  from->forward = to;

  // a closed upvalue's location points at its own closed field
  // the pointer has to follow the object
  if (to->type == OBJ_UPVALUE) {
    ObjUpvalue* upvalue = (ObjUpvalue*)to;
    if (upvalue->location == &((ObjUpvalue*)from)->closed) {
      upvalue->location = &upvalue->closed;
    }
  }

#ifdef DEBUG_LOG_GC
  printf("%p -> %p copy ", (void*)from, (void*)to);
  printValue(OBJ_VAL(to));
  printf("\n");
#endif
  return to;
}

static void evacuateValue(Value* value) {
  if (IS_OBJ(*value)) *value = OBJ_VAL(evacuate(AS_OBJ(*value)));
}

// update every pointer inside an already copied object
static void scanObject(Obj* object) {
  switch (object->type) {
    case OBJ_CLOSURE: {
      ObjClosure* closure = (ObjClosure*)object;
      closure->function = (ObjFunction*)evacuate((Obj*)closure->function);
      for (int i = 0; i < closure->upvalueCount; i++) {
        closure->upvalues[i] = (ObjUpvalue*)evacuate((Obj*)closure->upvalues[i]);
      }
      break;
    }
    case OBJ_FUNCTION: {
      ObjFunction* function = (ObjFunction*)object;
      function->name = (ObjString*)evacuate((Obj*)function->name);
      for (int i = 0; i < function->chunk.constants.count; i++) {
        evacuateValue(&function->chunk.constants.values[i]);
      }
      break;
    }
    case OBJ_UPVALUE:
      // `next` is deliberately not followed: it's only meaningful while
      // the upvalue is open, and the roots pass fixes up the open list.
      evacuateValue(&((ObjUpvalue*)object)->closed);
      break;
    case OBJ_NATIVE:
    case OBJ_STRING:
      break;
  }
}

// keys and values are roots
// entries stay in their slots when the key pointer changes
static void evacuateTable(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->key == NULL) continue;
    entry->key = (ObjString*)evacuate((Obj*)entry->key);
    evacuateValue(&entry->value);
  }
}

// drop dead keys and forward the survivors
static void updateWeakTable(Table* table) {
  for (int i = 0; i < table->capacity; i++) {
    Entry* entry = &table->entries[i];
    if (entry->key == NULL) continue;
    Obj* forward = entry->key->obj.forward;
    if (forward == NULL) {
      entry->key = NULL;               // tombstone, same as tableDelete
      entry->value = BOOL_VAL(true);
    } else {
      entry->key = (ObjString*)forward;
    }
  }
}

// finalize dead objects and free every block
static void releaseSpace(Space* space) {
  Block* block = space->first;
  while (block != NULL) {
    size_t offset = 0;
    while (offset < block->used) {
      Obj* object = (Obj*)(block->memory + offset);
      offset += alignUp(objectSize(object));
      if (object->forward == NULL) finalizeObject(object);
    }
    Block* next = block->next;
    free(block->memory);
    free(block);
    block = next;
  }
  space->first = space->last = NULL;
}

void collectGarbage() {
#ifdef DEBUG_LOG_GC
  printf("-- gc begin\n");
  size_t before = vm.bytesAllocated;
#endif

  Space fromSpace = heap;
  size_t fromBytes = spaceUsed(&fromSpace);
  toSpace.first = toSpace.last = NULL;

  // roots
  for (Value* slot = vm.stack; slot < vm.stackTop; slot++) {
    evacuateValue(slot);
  }
  for (int i = 0; i < vm.frameCount; i++) {
    vm.frames[i].closure = (ObjClosure*)evacuate((Obj*)vm.frames[i].closure);
  }
  ObjUpvalue** link = &vm.openUpvalues;
  while (*link != NULL) {
    ObjUpvalue* upvalue = (ObjUpvalue*)evacuate((Obj*)*link);
    *link = upvalue;
    link = &upvalue->next;   // the copy still holds the old next
  }
  evacuateTable(&vm.globals);

  // go through toSpace, fixing up children, which may append more objects to the end of toSpace
  Block* scanBlock = toSpace.first;
  size_t scanOffset = 0;
  while (scanBlock != NULL) {
    while (scanOffset < scanBlock->used) {
      Obj* object = (Obj*)(scanBlock->memory + scanOffset);
      scanOffset += alignUp(objectSize(object));
      scanObject(object);
    }
    if (scanBlock->next == NULL) break;
    scanBlock = scanBlock->next;
    scanOffset = 0;
  }

  updateWeakTable(&vm.strings);
  releaseSpace(&fromSpace);
  vm.bytesAllocated -= fromBytes;
  heap = toSpace;
  vm.nextGC = vm.bytesAllocated * GC_HEAP_GROW_FACTOR;
  vm.gcPending = false;

#ifdef DEBUG_LOG_GC
  printf("-- gc end\n");
  printf("   collected %zu bytes (from %zu to %zu) next at %zu\n",
         before - vm.bytesAllocated, before, vm.bytesAllocated, vm.nextGC);
#endif
}

void freeHeap() {
  releaseSpace(&heap);   // nothing is forwarded so everything gets finalized
}