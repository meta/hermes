# Internal Bytecode

## Promise

The Promise Internal Bytecode is generated on the fly by running:

```sh
$ utils/gen-promise-internal-bc.sh
```

## Writing internal JS

The files in this directory are concatenated in name order into one strict-mode function. That function runs once in every new runtime, before any user code, and what it defines stays reachable by user code afterwards. Two things follow: everything at top level is startup cost, and everything that runs later runs next to code that may have replaced the built-ins.

### Startup cost

Startup cost follows the number of definitions, not the number of lines. What costs is each closure created, each property added, each object literal built and each native call made at top level. Measured on a Release build in December 2026, defining and installing one method costs between about 1,000 and 4,000 machine instructions, and a small class with two private fields about 9,000. The cost of adding a property grows with the number of properties the object already has.

* Define methods in an object literal or a class body. Per method, a literal was the cheapest of the three ways measured, plain assignment came second, and `Object.defineProperty` with a fresh descriptor object per call cost the most.
* To install methods with built-in attributes, reuse one descriptor object and change its `value` between calls.
* Read a built-in into a local with a plain property read at top level. A table of intrinsics looked up by name, or a bound function per built-in, costs far more.
* A helper function that only exists to mirror a spec operation still costs a closure at boot. Write it only if it is called from more than one place.
* Compiling this directory to native code (`HERMESVM_INTERNAL_JAVASCRIPT_NATIVE`) does not make startup faster. The time goes to building objects, not to interpreting bytecode.

### Code that runs after boot

User code can replace any global and any property of a built-in object, and can add getters and setters to `Object.prototype` and `Array.prototype`. Code that runs after boot must behave the same whatever it has done.

* Use no global and no property of a built-in object. Read what you need into a local at top level. Code that runs only at boot can use built-ins freely.
* Call a function with an explicit receiver only through `$SHBuiltin.call(f, thisArg, ...args)`. `Function.prototype.call`, `apply`, `bind` and `Reflect.apply` can all be replaced.
* Give a descriptor object passed to `Object.defineProperty` a null prototype (`{__proto__: null, value: v, ...}`). Otherwise a `get` or `value` property that user code put on `Object.prototype` becomes part of the descriptor.
* Do not assign to an array index that does not exist yet. The assignment is a [[Set]], so a setter on `Array.prototype` receives the value and the element is never stored. Overwriting an element the array already has is safe.
* Create result objects with object literals. A literal defines its properties and no inherited setter runs; assigning the same properties one by one is a [[Set]] each time.
* Do not use `instanceof`. It consults `Symbol.hasInstance`, which user code can define. Call a captured `Object.prototype.isPrototypeOf` through `$SHBuiltin.call`.
* Keep internal slots in private class fields and test for them with `#field in obj`. Check that the value is an object first, because `in` throws for a primitive.

### Checking a change

* Count user instructions for an empty script (`perf stat -e instructions:u hvm empty.hbc`). The count is deterministic, so a difference of a few thousand is real. To find what a file costs, build the internal bytecode with and without it.
* For behaviour, run the old and the new implementation over objects that log every property read and call, and compare the logs. Two implementations can return the same results and still differ in what a getter or a proxy observes. `test/hermes/iterator-helpers-semantics.js` is such a log, kept as a test.
* For tampering, replace one built-in with a function that throws, in a fresh runtime, and use the feature. `test/hermes/iterator-helpers-intrinsics.js` does this.
* Run the test262 directory of the feature before and after, including the tests in the skiplist.
* The list of files is collected when CMake configures. After adding or removing a file, run `cmake -S <source> -B <build>` again in every build tree.
* Some debug-only tests count property reads for the whole process, startup included (`test/hermes/intrinsic-getters/*-stats.js`). A change to what runs at boot can shift their counts.

## Iterator helpers

`05-Iterator.js` implements `Iterator`, the `Iterator.prototype` helpers, `Iterator.from` and `Iterator.concat` from the Iterator sections of ECMA-262. It follows the rules above. These points are specific to it:

* A helper object and the wrapper that `Iterator.from` returns are instances of two internal classes. The prototype objects of those classes are `%IteratorHelperPrototype%` and `%WrapForValidIteratorPrototype%`. They inherit from `Iterator.prototype` and their `constructor` property is deleted.
* The spec describes a helper as a generator built from an abstract closure. Here the closure is a step function that returns the next value or a private sentinel. Only `return()` can make a `yield` complete abruptly, and what the spec does in that case is in a separate close function.
* Spec records are not objects. An iterator record is two locals, the iterator and its `next`, and a completion record is control flow.
* The built-in methods use method syntax, so they are not constructors and have no `prototype`.
* The order of observable operations (property reads, calls, proxy traps) follows the spec steps. A change that reorders them is a behaviour change even if every result is the same.

`test/hermes/iterator-helpers-boot.js` pins the installed properties and their attributes. The test262 tests are in `test/built-ins/Iterator` and `test/staging/sm/Iterator`.
