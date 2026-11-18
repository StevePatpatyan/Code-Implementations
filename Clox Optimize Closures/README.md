*Wrapping every ObjFunction in an ObjClosure introduces a level of indirection that has a performance cost. That cost isn’t necessary for functions that do not close over any variables, but it does let the runtime treat all calls uniformly.*

Here we change clox to only wrap functions in ObjClosures that need upvalues.


**compiler.c:**
1. At the end of function(), change the emitting to a closure only if the function's upvalue count is greater than 0, else, do standard constant.

**vm.h:**
1. In the CallFrame struct, include a normal function object like before on top of object closure for the case there are no upvalues.

**vm.c:**
1. In call(), have the frame assign the ObjFunction as adjusted to in vm.h.
2. In callValue(), add a case for a function object and adjust the arguments on the closure object case as well.
3. Change anything referencing closure->function to function.


*The complexity difference can be useful as we don't have to create a closure for every function. However, my implementation has the cost of potentially creating 2 objects. This maybe could be optimized by having a helper function that checks what type is needed and returns it without issue by casting it with a generic Obj type.*

See no_closure.lox and closure.lox for benchmarks.

No closures tend to be slightly faster. However, we must weight the benchmarks based on how the language tends to be used in the real world, like if it is callback-heavy, and if the improvement is big enough to sacrifise complexity. 