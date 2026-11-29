*We are going to replace the original Mark-Sweep garbage collection algorithm implementation with Cheney's Algorithm.*

*Cheney's algorithm is a copying garbage collector, meaning it copies all live objects from the old memory region into a fresh one, leaving a forwarding pointer behind in each original. A scan pointer then walks through the new region, copying whatever each object references and updating its pointers. When the scan catches up, everything live has been moved and compacted and the old region is discarded all at once.*

**object.h:**
1. In the Obj struct, replace next and isMarked fields with the forward Obj pointer, which is NULL or wherever the object copied during garbage collection.

**object.c:**
1. In allocateObject(), reeplace reallocate() with heapAllocate() and remove the mark-sweep exclusive fields and add the forward field allocation.

**vm.h:**
1. In VM struct, remove objects, grayCount, grayCapacity, grayStack. Add gcPending, bytesAllocated, and nextGC fields.

**vm.c:**
1. Adjust initVM() for the new fields.
2. In freeVM(), replace freeObjects() with freeHeap() to adjust to our new way of allocating objects.
3. At the top of the run() loop, we check if vm.gcPending is true. If it is, we collectGarbage().

**compiler.h:**
1. We can remove markCompilerRoots() since collection now just happens at the top of run loop so no need to mark the roots and Cheney's algorithm requires every root to be updated to the new object's address.

**compiler.c:**
1. We can remove markCompilerRoots().

**table.h and table.c:**
1. We can remove tableRemoveWhite() since it relied on isMarked field and its job will be moved to memory.c (See below). Also remove markTable().

**memory.h:**
1. Remove markObject(), markValue(), and freeObjects(). Add freeHeap() and heapAllocate().

**memory.c:**
1. Remove old functions.
2. Adjust reallocate() to include setting gcPending to true and checking if bytesAllowed is greater than nextGC bytes. If it is, set gcPending to true so we can collect.
3. In freeObject(), remove all FREE statements. So now it is called finalizeObject().
4. collectGarbage() now:
    - copies each directly reachable object into a fresh to-space, leaves a forwarding pointer in the original, and rewrites the root to the new address.
    - walks through toSpace with a scan pointer, evacuating each object's children and rewriting its fields. toSpace is the work queue so there is no gray stack.
    - updateWeakTable checks forwarding pointers. none means dead. Otherwise point at the new address.
    - walks the old blocks once and then objects with no forwarding pointer get their side arrays finalized, then all the old blocks are freed at once.
Many functions and struct were added to account for this change.


test.lox file included