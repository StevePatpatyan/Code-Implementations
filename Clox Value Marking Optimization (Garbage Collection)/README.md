*When the sweep phase traverses a live object, it clears the isMarked field to prepare it for the next collection cycle. A more efficient way is to flip the meaning of the mark bit each cycle instead of clearing it.*

*Every surviving object was set to the old markValue which is now exactly the unmarked value for the next cycle. So the sweep never has to write to live objects. Dead objects get freed anyway so their bit doesn't matter.*

**vm.h:**
1. Add the markValue field in VM struct.

**vm.c:**
1. Initialize new markValue field in initVM().

**object.c:**
1. In allocateObject(), since new objects are unmarked, set isMarked of it to opposite of vm.markValue.

**memory.c:**
1. In markObject(), instead of checking isMarked against a literal boolean, check if it is equal to vm.markValue. If it is, it is considered already marked. Otherwise, we set it to that markValue instead of just "true".
2. Now in sweep(), there is no need to set a live object isMarked to false. We remove that assignment statement. Also change the condition to check against the new vm.markValue.
3. In collectGarbage(), flip the vm.markValue value. Now everything that needs to be marked gets marked right away.

**table.c:**
1. In tableRemoveWhite(), change the condition so it's checking an object is not marked by checking that it is not equal to vm.markValue instead.