# Direct-Only Follow-ups: C ABI, `OptimizedEval` Doc, Error Parity

**Date:** 2026-12-25
**Base:** `98da39a21cba` (`D141145009`)
**Spec:** `doc/superpowers/specs/2026-12-25-direct-only-runtime-compiler-design.md`, which left the Direct C ABI library out of scope.

Three independent changes, one commit each.

## 1. `hermesabidirect`: the C ABI on the Direct-only VM

`hermesabi` (`API/hermes_abi/CMakeLists.txt`) compiles `hermes_vtable.cpp` and links `hermesvm_a`. Its only source entry point, `evaluate_javascript_source`, calls `hbc::createBCProviderFromSrc` without an optimization callback and without `requireIR`, so on a Direct-only VM it always compiles with DirectBCGen. No source change is needed, only a second library:

- `add_hermes_abi_library(<name> <vm>)` holds the existing recipe. It is called for `hermesabi`/`hermesvm_a` and, under `HERMES_ENABLE_DIRECT_BCGEN`, for `hermesabidirect`/`hermesvmdirect_a`.
- Like `hermesabi`, the library has no explicit type, so `BUILD_SHARED_LIBS` decides.
- Like `hermesabi`, it does not support `HERMESVM_EXCEPTION_ON_OOM`. The recipe means to warn about that but tests `HERMES_ENABLE_EH_RTTI`, which nothing sets. That is an existing bug: file a dz issue, leave the recipe as it is.

**Buck: no target.** `xplat/static_h/BUCK` builds no C ABI library for any variant (`hermes_vtable.cpp` and `HermesABIRuntimeWrapper.cpp` appear in no `srcs`), so there is nothing to parallel. The new test must be excluded from the `unittests/API/**/*.cpp` glob of `:HermesUnitTests`.

**Tests** (`unittests/API/HermesABIDirectTest.cpp`, target `HermesABIDirectTests`). It links only `hermesABIRuntimeWrapper` and `hermesabidirect`, so the VM comes from the library under test.

| Test | Fails when |
|---|---|
| `CompiledByDirectBCGen` (a message that differs from IRGen's; `hbc::hasIRCompiler()` is hidden when the library is shared) | the library links `hermesvm_a` |
| `EvaluateSource` (private field, generator, async + microtasks) | source evaluation through the ABI is rejected or miscompiled |
| `EvalAndFunctionConstructor` | runtime `eval`/`Function` need the IR compiler; an `eval` syntax error is not a catchable `SyntaxError` |
| `Errors` (parser, Sema, DirectBCGen, then a thrown JS value) | a compile error loses its message or is not a native exception; the runtime is unusable afterwards |
| `SourceBufferOwnership` (raw vtable) | the source buffer is leaked, or released twice, on success or on a DirectBCGen error |

The bytecode entry point is not tested: it does not depend on the compiler, and it is the same object code as in `hermesabi`.

**Proofs**, with the 16 IR symbol patterns of the Step 2 plan and `nm -C --defined-only`:

- `libhermesvm_a.a` (positive control) has all 16, `libhermesvmdirect_a.a` none.
- With `BUILD_SHARED_LIBS=ON` and `-Wl,-z,defs`, both C ABI libraries link. `libhermesabi.so` (positive control) has the 10 patterns that `--gc-sections` leaves in it, `libhermesabidirect.so` has none.

## 2. `RuntimeConfig::OptimizedEval` doc comment

`lib/VM/JSLib/eval.cpp` reads the flag only under `HERMESVM_ENABLE_OPTIMIZATION_AT_RUNTIME`. With that macro a Direct-only build rejects the optimization callback in `BCProviderFromSrc::create`, so global `eval` and `Function` raise `SyntaxError` when the flag is set. State both facts, keeping the backslash column. Comment only.

## 3. Error messages of DirectBCGen vs. IRGen (dz `01a28713-d325-70bd-8cd2-426b45dc375c`)

1. **Destructuring `null`/`undefined`: keep.** The spec requires the check before any property read, and IRGen has the same check with the same message, but leaves it out when the first property read throws anyway (`ESTreeIRGen.cpp`, `emitDestructuringObject`).
2. **TDZ error location: align.** IRGen reports `Builder.getLocation()`. The equivalent in Direct is `curLoc_`, which the `ThrowIfEmpty` emitted next to the diagnostic already uses. Report `curLoc_`, and delete the `loc` parameters of `emitTdzUninitThrow`, `emitDeclLoad` and `emitDeclStore`, which had no other use. One place does not set `curLoc_` like IRGen: the condition `"s" === typeof x` loads `x` without entering the `typeof` expression. Set the location there; this also moves the runtime location of whatever that load throws to the one IR has.
3. **`.call`/`.apply` on a non-callable: keep.** `5 is not a function` comes from the fast paths for `x.call(...)` and `x.apply(y, arguments)`, which call `x` without going through `Function.prototype`. The optimizer's `LowerBuiltinCalls` makes the same paths, so IR at `-O` prints the same message for them. (The conditions for the paths are not identical, for example when `arguments` has other uses.) Direct with `-Xg3`, which has no fast paths, prints `Can't call() non-callable` like IR at `-O0`.

There is one more difference, also kept. In the function that declares a variable, IRGen reports an error for any access that it emits before the declaration. Direct reports one only when its state for the variable is "uninitialized". After control flow that it does not track precisely (loops, `switch`, `for`-`in`/`of`/`await` heads, `finally` in generators and async functions), the state is "maybe initialized", and Direct emits a runtime check instead. That check throws `ReferenceError`, as the spec says.

**Tests:** `tdz-diag-loc.js` runs IR and Direct against the same line:column checks (fails before the change). `lref-load-location.js` gets a throwing global read in a `typeof` condition, for the runtime location. `error-messages.js` pins the two kept messages, and the runtime `ReferenceError` for a loop and a `switch`. In addition, compare the errors of IR and Direct on tens of thousands of random programs with TDZ accesses: Direct must report no location that IR does not.

## Verification

- CMake ASan+Debug+debugger+JIT+N-API: the new test, `APIDirectTests`, `check-hermes`.
- CMake Debug, `-Wl,-z,defs`, `BUILD_SHARED_LIBS` on and off.
- CMake `HERMES_ENABLE_DIRECT_BCGEN=OFF`: configures without the new targets; unit tests and `check-hermes`.
- Buck x86-64 and arm64: `:HermesUnitTests`, `:APIDirectTests`, `:lit`.
- Release: size of `hermes`, `libhermesvm.so`, `libhermesvmdirect.so` and the C ABI libraries; callgrind instruction counts of `hermes -Od`.

Buck builds no N-API target either (`API/napi` appears in no `srcs`; `unittests/napi` is excluded from the glob), so `HERMES_TEST_DIRECT_NAPI` stays a CMake-only configuration of `APIDirectTests`.
