*"A famous koan teaches us that “objects are a poor man’s closure” (and vice versa). Our VM doesn’t support objects yet, but now that we have closures we can approximate them."* 

Using closures, we will write a Lox program that models two-dimensional vector “objects”. It should:

Define a “constructor” function to create a new vector with the given x and y coordinates.

Provide “methods” to access the x and y coordinates of values returned from that constructor.

Define an addition “method” that adds two vectors and produces a third.


See vector.lox in chap25_closures directory:

* Constructor: Vector(x, y) is the constructor. Its parameters x and y are the object’s private state. Nothing outside can reach them except through the dispatch function.

* Accessors: v("x") and v("y") return the coordinates.

* Addition: v("add") returns a function that takes another vector and builds a new one. It reads the other vector’s coordinates through that vector’s own "x" and "y" methods, so it only uses the public interface.

* Closures involved: add captures x and y from Vector, one function level up from object. This exercises chained upvalue capture where the upvalue is pointing at an enclosing function’s upvalue. Vector’s locals are closed over when Vector returns, so each vector gets its own independent x and y.