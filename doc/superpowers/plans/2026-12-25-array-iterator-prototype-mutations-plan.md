# Array iteration respects %ArrayIteratorPrototype% changes: implementation plan

Spec: `doc/superpowers/specs/2026-12-25-array-iterator-prototype-mutations-design.md`
("the spec"). Issue: dz `01a2a5a8-d486`. Base: `98da39a21cba`. All paths are
relative to `xplat/static_h`; line numbers are at the base.

**Goal:** `IteratorBegin`, `IteratorNext` and `IteratorClose` observe `next` and
`return` of array iterators in the interpreter, both JITs and `shermes`,
without making any realistic program slower.

**Order:** the operand first (no behavior change), then the related defects,
which exist today for other iterators, then the change that lets arrays reach
them. Each task builds and passes the tests it names.

**Builds** (outside the checkout, clang, `-DLIBTINFO_FOUND=OFF
-DLIBREADLINE_FOUND=OFF`): `rel` = Release with `HERMESVM_ALLOW_JIT=2`; `asan`
= Debug, ASan, `-O1`, `HERMES_ENABLE_DEBUGGER=ON`,
`HERMES_MEMORY_INSTRUMENTATION=ON`, `HERMESVM_ALLOW_JIT=2`; `hsan` = Debug,
ASan, `-O1`, `HERMESVM_ALLOW_JIT=2`, `HERMESVM_SANITIZE_HANDLES=ON` (without
this option the VM ignores `-gc-sanitize-handles`).

## Task 1: source operand of IteratorClose

- `include/hermes/IR/Instrs.h:5505-5548`: `IteratorCloseInst(iterator,
  sourceOrNext, ignoreInnerException)`, `getSourceOrNext()`; remove the unused
  `TargetList`. `IRBuilder.{h,cpp}`: the same parameter.
  `IRVerifier.cpp:1771`, `BCGen/HBC/Passes.cpp:196` and
  `BCGen/SH/LoadConstants.cpp:150` use `IgnoreInnerExceptionIdx` by name and
  need no change. The side effects do not change: the operand is a value.
- `lib/IRGen/ESTreeIRGen.h:1912`: `emitIteratorClose` loads both stack slots.
- `include/hermes/BCGen/HBC/BytecodeList.def:934`: `DEFINE_OPCODE_3(
  IteratorClose, Reg8, Reg8, UInt8)`. The disassembler is generated from it.
- `lib/BCGen/HBC/ISel.cpp:2237`, `lib/BCGen/SH/SH.cpp:1887`: emit the operand.
- DirectBCGen: `emitIteratorClose(iter, srcOrNext, ignoreInner)`,
  `emitGuardedIteratorClose` and `emitGenLoopCloseCleanup` take the register
  (`kInvalidReg` for the async caller, which does not use it). Callers:
  `DirectFuncEmitter-stmt.cpp:890,906,916`,
  `DirectFuncEmitter-expr.cpp:4542,4667,4680,4689`,
  `DirectFuncEmitter-gen.cpp:1868`. Both inputs use `shortIn`.
- `include/hermes/VM/static_h.h:1583` and `_sh_ljs_iterator_close_rjs`: the new
  parameter; `lib/VM/JIT/JitCompiler.cpp:1681`,
  `lib/VM/JIT/{x86-64,arm64}/JitEmitter{.h,-array.cpp}`: sync the source to the
  frame and pass its address as the third argument, the flag as the fourth.
- `lib/VM/Interpreter.cpp:3385`: the flag is `op3`.
- `doc/IR.md`, comments of the opcodes and of the C functions, for the operand
  and the new conditions. The comments, and the one in the x86-64
  `iteratorBegin`, also describe the results of `IteratorBegin` wrongly today:
  it returns the iterator, not the `[Symbol.iterator]` property, and stores
  `next` in the source register. `IteratorClose` ignores only catchable
  exceptions.
- Regenerate the ten tests which print the instruction (`ninja update-lit`
  with `LIT_FILTER`) and read the differences: only the operand, its
  `LoadStackInst`, numbering and registers may change.

Check: `check-hermes` on `asan` passes except the known failure
`jit/x86-64/strings.js` (fails at the base in this configuration).

## Task 2: related defects

- `Operations.cpp:3901`: throw if `next` is not callable. The throw is in a
  `[[noreturn]]`, out-of-line function, called while no `LocalsRAII` is active;
  otherwise the function saves one more register on its fast path. `done` is
  tested with `isBool()` before calling `toBoolean`, which pays for the check.
- `iteratorClose`: `getNamed_RJS` plus `checkMethod`, the shared second half of
  `getMethod`.
  An uncatchable exception thrown by it is returned immediately.
- `lib/InternalJavaScript/20-MathPrototypeSumPrecise.js`: index loop, swaps with
  a temporary.

- `utils/testsuite/skiplist.json:2192-2193`: remove
  `staging/sm/destructuring/order.js` and `order-super.js`, which pass with the
  Proxy key fixed.

Check: with a custom iterator, `next: 1` raises a TypeError with `-Xjit=force`
and in `shermes`, and a Proxy gets the key `"return"` as a string. The edge case
test covers both, and `Math.sumPrecise`, from Task 4 on.

## Task 3: facts, IteratorBegin and IteratorClose in the VM

- `include/hermes/VM/HiddenClass.h:125-126`: the unused bit becomes the generic
  protector flag `watchedByRuntime`; `getWatchedByRuntime()`;
  `markAsWatchedByRuntime` next to `markAsCachedUsingEpoch` (`:558`), in
  place for a dictionary, else through `updateClassFlags`.
- `lib/VM/JSLib/Array.cpp:478`, `:580`: the flag has no effect on
  `arrayFastPathCheck`, so it is cleared like `isCachedUsingEpoch`.
- `JSObject::setWatchedByRuntime`: `setCachedUsingEpoch`, which
  materializes lazy objects and leaves typed ones alone; return if the object is
  typed (`HiddenClass::updateClassFlags` must not be called for typed classes,
  `HiddenClass.cpp:770-774`); then the second flag, with
  `updateClassIgnoringEpochUnsafe`.
- `JSObject::updateClass` (`include/hermes/VM/JSObject.h:1466`): test the flags
  of the new class, which is at hand (they are inherited in every transition);
  if marked, increment the epoch, and if `watchedByRuntime`, call out-of-line
  `runtime.onWatchedObjectChanged()` (non-allocating `NoAllocScope` in
  `lib/VM/Runtime.cpp`, currently resetting `arrayIterationFacts`).
- `JSObject::preventExtensionsNonProxy` (`lib/VM/JSObject.cpp:3118`): return if
  the object is not extensible, after materializing it.
- `include/hermes/VM/RuntimeHermesValueFields.def`:
  `arrayIteratorPrototypeNext`, set in `lib/VM/JSLib/ArrayIterator.cpp:29`.
- `include/hermes/VM/Runtime.h`: `struct ArrayIterationFacts` with `known`,
  `haveMethodSlots`, `noReturn`, `valuesSlot`, `nextSlot`, all false or 0 when
  reset, so that the fast checks test one `bool`.
- `Operations.{h,cpp}`: `canIterateArrayByIndex`, `closeArrayIterationByIndex`;
  static `determineArrayIterationFacts` (mark each object, then look; store the
  facts last) and `isArrayIteratorBuiltinSlowPath`.
- `include/hermes/VM/JSArray.h`: `JSArrayIterator::setNextIndex`. A parameter of
  `create` would cost the generic path 5 instructions per iterator.
- `Interpreter-slowpaths.cpp:327` and `_sh_ljs_iterator_begin_rjs`: use
  `canIterateArrayByIndex`. `Interpreter.cpp:3373` and
  `_sh_ljs_iterator_close_rjs`: objects as before; else, unless `noReturn` is
  set, `closeArrayIterationByIndex`.

Check: the two XFAIL tests report XPASS; remove their `XFAIL`.

## Task 4: tests

- `test/hermes/array-iterator-proto-edge-cases.js`: all cases of the spec, run
  with `-O`, `-O0` and `%shermes`. `test/BCGen/HBC/Direct/` and `test/jit/`
  have files of the same name which run it with `-Od`, and with `-Xjit=force`
  at `-O` and `-Od`. Expected values are compared with Node: only the texts of
  error messages may differ. Node 22 has no `Math.sumPrecise`; its two expected
  values are the exact sums rounded once (computed with Python's `Fraction`).
- `test/hermes/array-iterator-uncatchable-return.js` (also from `test/jit`) and
  `test/hermes/uncatchable-iterator-return-getter.js`.
- `test/BCGen/HBC/Direct/wide-mode.js`: both `MovLong`s before `IteratorClose`,
  and the element that `return` reads from the source.
- `unittests/VMRuntime/OperationsTest.cpp`: `ArrayIterationTest` as in the spec.

Each must fail when what it covers is broken. Mutations to try, one at a time:

| mutation | must fail |
|---|---|
| never compare slot N | edge cases, `Methods` |
| never compare slot V | edge cases, `Methods` |
| `updateClass` / `onWatchedObjectChanged` does not reset the facts | edge cases, `Methods`, `Return` |
| `updateClass` resets them for every marked object | `UnrelatedChange` |
| objects of the chain after the first are not marked | edge cases, `Return`, `OtherParents` |
| the flag is not set on an object which is a dictionary already | edge cases, `InitiallyDictionaries` |
| typed objects are not skipped | `OtherParents` (assertion) |
| `Array.prototype` is not marked | edge cases (another property reuses the slot), `Methods` |
| an accessor is accepted as fact 1 | `Methods` |
| a fact that does not hold is not remembered (`known` stays false) | `Methods`, `Return` |
| an uncatchable error is ignored | `array-iterator-uncatchable-return.js`; in the JIT, its run from `test/jit` |
| a complete iteration is closed | edge cases |
| Proxy or host objects are looked up like others | `OtherParents` |
| marking a dictionary makes it non-cacheable | `InitiallyDictionaries` |
| a host object among the parents of the array is looked up | `Arrays` |
| `setNextIndex` removed | edge cases |
| Direct passes the iterator as the source | edge cases, `wide-mode` |
| the JIT passes the iterator as the source | edge cases in `test/jit` |
| `iteratorClose` uses `getMethod` with a symbol | edge cases (Proxy key) |
| no callable check | edge cases in `test/jit` |
| each of the three changes of `Math.sumPrecise` restored | edge cases |

Removing `syncToFrame(frSourceOrNext)` from the JITs' `iteratorClose` is not
observable: `syncAllFRTempExcept({})` syncs every register that can hold a
pointer. It stays, as in `iteratorNext`, because the callee reads the frame.

## Task 5: verification

- `asan`: `check-hermes` with `LIT_OPTS=-j16`.
- A build without the JIT (the default): `check-hermes`, so that no test
  depends on it without saying so.
- `hsan`: `check-hermes` with `LIT_FILTER=array-iterator`,
  `LIT_HERMES_EXTRA_FLAGS=-gc-sanitize-handles=1` and
  `LIT_SHERMES_EXTRA_FLAGS=-Wx,-gc-sanitize-handles=1`, and
  `HermesVMRuntimeTests`.
- BUCK x86-64: `:HermesUnitTests`, `:lit`, and test262 with both compilers:
  `:testsuite_tests`, `:testsuite_tests_opt`, `:testsuite_tests_direct`. BUCK
  arm64 (`@fbsource//xplat/mode/hermes/linux_arm64`): `:HermesUnitTests`, `:lit`,
  `:lit` with `-m 'fbsource//xplat/hermes_common:sh_jit_mode[enabled]'`, and
  test262 with the JIT, `:testsuite_tests_jit`. BUCK has no JIT on x86-64, so
  test262 with the x86-64 JIT is run by `utils/test_runner.py` with the `rel`
  build and `--vm-args=-Xjit=force`.
  BUCK's `:lit` drops every `%shermes` line, so `shermes` is covered only by
  `check-hermes`, on x86-64.
- Callgrind, Release, base against the change: the programs of the spec's cost
  table and Octane, each with `-O`, `-O -Xjit=force` and `-Od`. Update the
  table. Any increase that is not in the spec's list is fixed or added with a
  reason.
- Sizes of the Release `libhermesvm.so` and `hermes`, and of the bytecode of
  the benchmarks.
- `arc f` and `arc lint` on the changed files.
- `dz close 01a2a5a8 --as fixed`.
