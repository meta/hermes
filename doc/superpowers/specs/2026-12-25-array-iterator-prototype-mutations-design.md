# Array iteration by index must respect changes to %ArrayIteratorPrototype%

Fixes dz `01a2a5a8-d486` ("IteratorBegin/IteratorNext/IteratorClose array
fast path ignores %ArrayIteratorPrototype% mutations"). Line numbers are at
`98da39a21cba`; all paths are relative to `xplat/static_h`.

## Problem

`for-of` and array destructuring compile to `IteratorBegin`, `IteratorNext`
and `IteratorClose`. When the source is a `JSArray` whose
`[Symbol.iterator]` is the builtin `Array.prototype.values`,
`IteratorBegin` returns the number 0 instead of an iterator
(`lib/VM/Interpreter-slowpaths.cpp:331-352`), `IteratorNext` treats a
number as an index into the array (`:373-412`), and `IteratorClose` does
nothing unless its operand is an object (`lib/VM/Interpreter.cpp:3373-3396`).
`_sh_ljs_iterator_{begin,next,close}_rjs`
(`lib/VM/Operations.cpp:3804-3970`) repeat the same logic for `shermes`
output and for both JITs, which only call them
(`lib/VM/JIT/{x86-64,arm64}/JitEmitter-array.cpp`). IRGen and DirectBCGen
emit the same three instructions, so every mode is affected.

ECMAScript makes two more lookups that the index iteration skips:

- GetIterator gets `next` from the iterator once, when the iteration
  starts. A replaced `%ArrayIteratorPrototype%.next` is ignored.
- IteratorClose gets `return` when an unfinished iteration is closed.
  `return` does not exist by default. One added to
  `%ArrayIteratorPrototype%`, `%IteratorPrototype%` or `Object.prototype`
  is ignored, whether it was added before the loop, in its body, or while
  a generator was suspended in it.

## Semantics to implement

1. `IteratorBegin` may choose the index only if GetIterator would call the
   builtin `Array.prototype.values` and then read the builtin
   `%ArrayIteratorPrototype%.next`, without running any other JS.
2. Later changes to `next` do not affect a running iteration.
   `IteratorNext` does not change.
3. `IteratorClose` with a number must look up `return` at that moment. If
   it exists, call it on an array iterator of the source array, positioned
   at the current index. The iterator is observable as `this`: `return() {
   return this.next(); }` must produce the next element. Creating it as
   late as this is not observable: nothing could have referred to it
   before, and the builtin `next` only reads `length` and the elements,
   which `IteratorNext` did in the same order.

## IteratorClose needs the source array

`IteratorClose` has the iterator (or index) and a flag. Requirement 3
needs the array too, which is in the other register of the pair that
`IteratorBegin` and `IteratorNext` use. Nothing else records it, and a
number cannot carry a pointer. So `IteratorClose` gets that register as an
operand, in the same position as in `IteratorNext`:

- bytecode: `DEFINE_OPCODE_3(IteratorClose, Reg8, Reg8, UInt8)`;
- IR: `IteratorCloseInst %iterator, %sourceOrNext, %ignoreInnerException`;
- C: `_sh_ljs_iterator_close_rjs(shr, iteratorOrIdx, srcOrNext,
  ignoreExceptions)`.

Both compilers have the value at every close. `ESTreeIRGen::IteratorRecord`
already holds both stack slots (`lib/IRGen/ESTreeIRGen.h:1876-1883`).
DirectBCGen allocates both registers for the whole statement and frees them
after the last close (`DirectFuncEmitter-expr.cpp:4528-4531`, `:4698-4699`;
`DirectFuncEmitter-stmt.cpp:843-856`); in generators all allocated temps are
saved across a yield. The register stays live a little longer than before:
until the close instead of the last `IteratorNext`.

`BYTECODE_VERSION` stays 100. That number belongs to trunk and has not
been released (5e76a0949dbc); earlier format changes since it was
introduced did not change it either (8e34094cc209 inserted an opcode). As
with those, bytecode compiled by an older trunk build must be recompiled:
the version check (`lib/BCGen/HBC/BCProvider.cpp:79-96`) does not catch it.
The C functions in `static_h.h` are not a stable ABI; `shermes` output is
always built with the headers and the runtime of the same revision.

## Detecting the changes

`Runtime::arrayIterationFacts` records two facts about the objects involved:

1. **Where the methods are.** `[Symbol.iterator]` is an own data property
   of `Array.prototype` in slot V, and `next` is an own data property of
   `%ArrayIteratorPrototype%` in slot N.
2. **Array iterators have no `return`.** No object from
   `%ArrayIteratorPrototype%` to the end of its parent chain has it, and
   none of them is a Proxy or host object, where looking it up could run
   JS.

They are determined together, by `determineArrayIterationFacts(Runtime &)`,
when an instruction needs one and they are not known. The result is kept also
if a fact does not hold, so a program that adds `return` still has a fast
`IteratorBegin`, and does not repeat the lookups.

They must be reset when any of these objects changes, except by a write to
an existing data property, which cannot affect fact 2 and leaves the slots
of fact 1 where they are. For fact 1, each `IteratorBegin` compares the
values in slots V and N with the builtins. `Array.prototype.values` is
recorded already (`arrayPrototypeValues`); `next` gets a new runtime field,
`arrayIteratorPrototypeNext`.

### Resetting the facts

The VM already watches some objects for the same kind of change. An object
marked with `JSObject::setCachedUsingEpoch` has the flag
`isCachedUsingEpoch` in its class, and each change increments
`Runtime::parentCacheEpoch_`, which invalidates property caches:

- `JSObject::updateClass` tests the flag on every class update
  (`include/hermes/VM/JSObject.h:1466-1477`). Adding, deleting and
  reconfiguring a property (`lib/VM/JSObject.cpp:3715`, `:276`) and
  changing the parent (`:384`) always go through it, also when the object
  is a dictionary and keeps the same class.
- Class transitions and copies to a dictionary keep the flags
  (`lib/VM/HiddenClass.cpp:277`, `:557`, `:700`, `:893`).
- The JITs' inline property adds, and the interpreter's, test the flag or go
  through `updateClass` (`JitEmitter-internal.cpp`,
  `classFlagsCachedUsingEpochMask`).
- Typed objects are never marked, because neither their class nor their
  parent can change (`JSObject.cpp:3444-3448`). Lazy objects are
  materialized before they are marked (`:3449-3452`).

The epoch itself is not a good way to validate the facts, because all marked
objects share it. A program that keeps changing others, e.g. by creating
prototypes and adding methods after the first instance, would lose the facts
each time (measured: up to 3.8 times slower than today).

So there is a second, generic protector flag, `ClassFlags::watchedByRuntime`.
`determineArrayIterationFacts` sets it, with `isCachedUsingEpoch`, on
`Array.prototype` and on every object of the chain of
`%ArrayIteratorPrototype%` that it looks at, whichever they are, before it
looks. `updateClass` tests it only if `isCachedUsingEpoch` is set, and calls
out-of-line `Runtime::onWatchedObjectChanged()` (which runs under
`NoAllocScope` and resets `arrayIterationFacts`, and can host future builtin
protectors without needing another `ClassFlags` bit). Everything that respects
the first flag thus respects the second without a change, and the cost for
other marked objects is one test per change (2 instructions). Unmarked objects
pay nothing.

If the walk stops early, at an object that has `return`, a Proxy or a host
object, the objects after it are not marked. Fact 2 does not hold then, and
it stays so until one of the marked objects changes. A change further on can
only make this answer unnecessarily pessimistic.

A flag can be left on an object that is no longer in the chain. Its changes
then reset the facts for nothing.

`updateClass` cannot tell a dictionary that changed in place from one that
did not change, so callers should not call it for nothing.
`preventExtensionsNonProxy` does, for an object which is not extensible
already (`JSObject.cpp:3118-3135`); it returns early instead.

Like `arrayPrototypeValues`, `setPrototypeAdd`, `regExpPrototypeExec` and the
other builtins that the VM recognizes, `arrayIteratorPrototypeNext` is a strong
root. It keeps one builtin function, and what a program attached to it, alive
after the program replaces it. The alternative, recognizing the builtin by its
kind, native pointer and context, costs more on every loop.

### IteratorBegin

`bool canIterateArrayByIndex(Runtime &, Handle<JSArray>)` in
`Operations.cpp`, called by the interpreter and by
`_sh_ljs_iterator_begin_rjs`:

1. If the facts are not known, determine them. If fact 1 doesn't hold,
   return false.
2. If slot N does not contain the builtin `next`, return false.
3. If the class of the array is `classJSArray`, return whether slot V
   contains the builtin `values`. `classJSArray` is the class of arrays
   that never got a named property. It is shared and never a dictionary,
   so it has no `[Symbol.iterator]`, and its parent, part of the class, is
   `Array.prototype` (`lib/VM/JSLib/GlobalObject.cpp:521`).
4. Otherwise look for `[Symbol.iterator]` in the array and its parents.
   On reaching `Array.prototype` use slot V again. Return false on a Proxy,
   host or lazy object.

Step 3 replaces two hash table lookups that every `IteratorBegin` does
today, so the added checks cost less than what it saves. Step 4 does one
lookup less than today when the array inherits from `Array.prototype`.

When the function returns false, `getIterator` runs the generic protocol,
which is always correct, only slower.

Step 4 also fixes a separate defect. Today, if a parent of the array is a
Proxy, the fast path runs its `get` trap (`JSObject::getNamedSlotValue`)
and, if the result is not the builtin, getIterator runs it again. Returning
false leaves it to getIterator to run it once.

### IteratorClose

If the operand is an object, `iteratorClose` is called as today. Otherwise,
if fact 2 is known to hold, there is nothing to do. If not,
`closeArrayIterationByIndex(Runtime &, index, array)` in `Operations.cpp`
decides:

- undefined (the iteration is complete): nothing to do;
- determine the facts if they are not known; if there is no `return`, nothing
  to do;
- otherwise create a `JSArrayIterator` for the array with the index as its
  next index, and call `iteratorClose` on it. It does the observable lookup
  of `return`, once, so a `return` that is undefined or null, a getter, and
  a Proxy in the chain need no special handling.

Exceptions are dropped if the flag says so, as today, except uncatchable
ones.

## Related defects that the change exposes

These exist today for other iterators. Now a program can reach them with an
array, so they are fixed here.

1. `_sh_ljs_iterator_next_rjs` casts `next` to `Callable` without a check
   (`Operations.cpp:3906-3908`). The interpreter checks and raises a
   TypeError (`Interpreter-slowpaths.cpp:418-420`). If `next` is not
   callable, the JIT and `shermes` crash in Release builds. The check is
   added.
2. `iteratorClose` gets `return` with `getMethod` and a key that is a
   `SymbolID` in a `PinnedValue` (`Operations.cpp:1857-1858`), i.e. a
   Symbol value. Ordinary objects do not notice, but the `get` trap of a
   Proxy receives a Symbol instead of the string `"return"`. It uses
   `JSObject::getNamed_RJS` instead, which passes a string to Proxies and is
   faster. No other caller of `getMethod` uses the ID of a string.
3. `iteratorClose` ignores an uncatchable exception thrown while it gets
   `return`, by a getter or a Proxy, if it closes the iterator because of
   another exception. For a call of `return` it already handles this
   (`Operations.cpp:1885-1890`); getting it is treated the same.
4. `Math.sumPrecise` is written in JS and uses `for-of` and array patterns on
   its own arrays
   (`lib/InternalJavaScript/20-MathPrototypeSumPrecise.js:113`, `:115`,
   `:127`). These must not call methods which user code installed. They
   become an index loop and swaps with a temporary. It is the only internal
   JS that does this. The other `for-of` loops in `lib/InternalJavaScript`
   (`01-Promise.js` and line 80 of the same file) iterate an argument of the
   caller, where the specification requires the protocol to be observable.

## GC and reentry

Marking an object and looking up a property may allocate, so objects of the
chain walks are kept in `PinnedValue`s; the runtime's own fields are roots.
The facts contain no references. None of the checks runs JS: Proxies and
host objects are recognized by flags before a lookup reaches them. So no
object can change between marking it and storing the facts. Both new functions
return normally, so their `LocalsRAII` ends before
`_sh_ljs_iterator_close_rjs` calls `_sh_throw_current`.

## Cost

Callgrind instruction counts of a prototype, Release, x86-64, relative to
`98da39a21cba`; whole programs with 20,000 to 100,000 executions of the
statement:

| | interpreter `-O` | JIT | interpreter `-Od` |
|---|---|---|---|
| `[x, y] = a` | -20% | -27% | -21% |
| `for (x of a)`, 3 elements | -14% | -21% | -16% |
| the same with `break` | -20% | -29% | -25% |
| `for (x of a)`, 1000 elements | -0.05% | -0.09% | -0.07% |
| array with a named property | -5.4% | -7.8% | -6.4% |
| instance of a subclass of Array | -1.8% | -3.9% | -3.0% |
| typed array, complete | +0.01% | +0.16% | 0.00% |
| Set, complete | +0.01% | +0.13% | 0.00% |
| `[x, y] = set` | -8.3% | -8.7% | -8.5% |
| custom iterator with `break` | -9.5% | -11% | -10% |
| generator with `break` | -3.8% | -5.2% | -4.1% |
| `p.k = 1; delete p.k; [x, y] = a`, `p` marked | -5.0% | -6.2% | -5.2% |
| new parent and child, add to the parent, `[x, y] = a` | -1.8% | -2.5% | -1.9% |
| the same after a deletion from `Object.prototype` | -1.8% | -2.2% | -1.9% |
| `p.x = 1; delete p.x; [x] = a` with an extra parent in the chain | -5.2% | -6.3% | -5.4% |
| new constructor with methods, `for (x of a) break` | -0.6% | -0.4% | -1.2% |
| `p.k = 1; delete p.k`, `p` marked, no iteration | +0.13% | +0.13% | +0.13% |
| array with own `[Symbol.iterator] = Array.prototype.values` | +5.4% | +3.0% | +3.8% |
| `Array.prototype.x = 1; delete Array.prototype.x; [x] = a` | +6.3% | +5.9% | +6.2% |

What gets slower, and is accepted:

- A change of a marked object: the test of the second flag, 2 instructions out
  of several hundred.
- An array with an own `[Symbol.iterator]` that is the builtin, by 13 to 25
  instructions per loop. It had one lookup before and still has it, and the
  check of `next` is new and required.
- A program that keeps changing one of the objects themselves between
  iterations: the facts are determined again each time (five lookups; about 300
  instructions more than are saved). Objects that are marked already are not
  marked again.
- A program that deletes `Array.prototype[Symbol.iterator]`, or makes it an
  accessor, while arrays still have the builtin by another way (an own
  property, or a parent of `Array.prototype`): fact 1 does not hold, and these
  arrays use the generic protocol, several times slower. This could be
  supported by a second way to validate `next`, but it is not worth the code:
  the program would have to remove the builtin and put the same function
  elsewhere.
- JIT code calling the generic iteration: 1 to 2 instructions per element for
  the check of `next` (see below).

## Rejected alternatives

- **A flag cleared by writes to `%ArrayIteratorPrototype%`.** Every
  property write path (the interpreter's and both JITs' inline caches,
  `JSObject`) would have to test for the object. The cost would be on all
  programs.
- **The parent cache epoch**, without a flag. See above. Comparing the classes
  of the objects when the epoch changed was tried in addition. It does not
  work for dictionaries, which one deletion from `Object.prototype` (a known
  polyfill for `globalThis` does this) or 64 properties create, and it needs
  weak references to the classes.
- **Comparing `this` with the four original objects in `updateClass`**, which
  needs no flag bit. It costs more per change, and it does not cover other
  objects that a program puts into the chain.
- **Closing with a new iterator that is already exhausted**, which needs no
  operand. `this.next()` in `return` would give the wrong result.

## Not covered

- `[...array]` and `new Set(array)` have their own index loops with the same
  missing check of `next`, and the TypedArray constructor has its own form of
  the check: dz `01a2b088-d4b3`. They can use `canIterateArrayByIndex`.
- With `-Xenable-tdz`, the IR compiler does not close the iterator, of
  whatever kind, when the TDZ check of a destructuring target throws: dz
  `01a2b088-d541`. That is a missing try block in IRGen, found while testing
  this change. It does not depend on how arrays are iterated.
- An elision in an array pattern reads `value` of the iterator result, which it
  must not: dz `01a2b0b9-44e5`. This too is the same for every iterator today,
  and it needs another change of `IteratorNext` and both compilers.

## Tests

The two XFAIL tests (`test/hermes/array-iterator-proto-mutation.js` and
`test/BCGen/HBC/Direct/array-iterator-proto-mutation.js`) must pass.

A new lit test, run with `-O`, `-O0`, `-Od`, with `-Xjit=force` for both
compilers, and through `%shermes`. Its expectations are checked against
Node. Every case runs the code first unmodified, including unfinished
iterations, so that both facts are known before the change:

- `next` replaced by assignment, by `defineProperty` with a value and with
  a getter (called once per loop), deleted (TypeError), not callable
  (TypeError, but not for the empty pattern, which never calls it), and
  restored;
- `next` replaced during an iteration: the current loop is unaffected, a
  loop started after that sees it, and `this.next()` in `return` sees it;
- `return` on each of the three objects of the chain, as a value, as a
  getter, undefined, null, and not callable; on a new prototype or Proxy
  given to `%ArrayIteratorPrototype%` by `Object.setPrototypeOf`. For the
  Proxy: the key, the receiver and the number of traps;
- `return` added in the body of the loop, in the setter of a destructuring
  target, and while a generator is suspended, where it must continue at the
  right element of the source; with `break`, `return`, `throw`, and
  `continue` to an outer loop;
- `return` not called when the iteration is complete, including by
  destructuring that reads past the end, and when `next` itself throws;
- `this` in `return`: an array iterator which continues at the right
  element; the result is checked to be an object, except after a throw;
- objects that are dictionaries already when the facts are established, then
  changed;
- an unrelated marked object changed before and after the change;
- `Array.prototype[Symbol.iterator]` replaced after the facts are cached;
  arrays with own properties, with an own `[Symbol.iterator]`, with a null
  or Proxy prototype whose `get` trap must run once, and instances of a
  subclass that overrides `[Symbol.iterator]`;
- `Math.sumPrecise` with `next` and `return` patched, with an input that
  takes each of the two swaps (the second needs an overflow): the correct sum
  and no calls.

An uncatchable error (`quit()`) thrown by `return` while a loop is left by an
exception, or by getting `return`, must end the program.

The output of a script is the same whether the fast path is used or not, so a
unit test (`unittests/VMRuntime`) checks `canIterateArrayByIndex` and the
facts directly: before a change, after it and after restoring; that a fact
which does not hold is remembered; that an unrelated change of the epoch does
not reset the facts; changes of an object which is a dictionary already; and
other objects in the chain: ordinary, lazy, Proxy and host object.

Existing tests: `test/BCGen/HBC/Direct/wide-mode.js` gets a case where both
registers of `IteratorClose` need a `MovLong`. Ten tests which print
`IteratorCloseInst` (`test/IRGen`, `test/Optimizer/regress_mem2reg_load.js`,
`test/BCGen/HBC/RA/phi_regress_no_deadcode_liveness.js`) are regenerated and
the differences reviewed. `doc/IR.md` and the comments in
`BytecodeList.def` and `static_h.h` describe the new operand and conditions.
