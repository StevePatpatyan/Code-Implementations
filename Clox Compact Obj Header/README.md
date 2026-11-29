*The Obj header struct at the top of each object now has three fields: type, isMarked, and next for garbage collection functionalities. To see how much size the struct takes up, make and run with the new code in main that prints size of header. On 64-bit architectures, it should originally be 16 bytes with the original chap26_garbage code. THe below instructions show this folder's implementation that makes it more compact.*

Since we really only need 49 bits to fit all of the data in. We can just use one 64-bit int to pack all of it in without as much padding.

**object.h:**
1. Replace all the fields in Obj struct to a uint64_t called "header".
2. Add the setter and getter functions for getting certain parts of the int to get certain fields of the Obj header struct.
3. Change isObjType() to use the new function to get the type rather than from the old field.

**object.c:**
1. In allocateObject(), fix object initialization by replacing old field setting with setting the new header bytes.

There are many other places where we have to replace the old fields with just adjusting header int bits instead by using our setters and getters. It is done here in this implementation.


*There is a small runtime expense when shifting and masking the bits*