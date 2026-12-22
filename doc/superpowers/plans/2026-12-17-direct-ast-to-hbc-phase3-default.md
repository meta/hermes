# Direct AST-to-HBC Compiler (Phase 3: Enable Direct by Default) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Enable Direct AST-to-HBC as the default compiler for direct source execution (`hermes` CLI without explicit `-O*`, `BCProviderFromSrc::create` when `!runOptimizationPasses`, `RuntimeConfig::DirectBCGen`, `CompileFlags::directBCGen`, and `hdb`), leaving explicit `-O`, `-O4`, `-O0`, `-Og`, offline `hermesc` / `-emit-binary` / `-dump-*`, `-typed`, `-commonjs`, and `-basic-block-profiling` on the IR pipeline, with all 5,330+ Hermes tests passing with 0 unexpected failures.

**Architecture:** Grounded in a full-suite (5,329-test) impact probe (`5,010` immediate passes, `0` crashes/ASan/semantic failures, `25` categorized failures) plus Codex plan review finding `D5`, Phase 3 consists of 4 cleanly separated tasks:
1. **Task 1 (Independent pre-existing VM debugger bug fix):** Add missing `OpCode::JmpTypeOfIs` handling to `Debugger::findJumpTarget` (`lib/VM/Debugger/Debugger.cpp:64-83`) + regression test in `unittests/API/DebuggerTest.cpp` (kept as its own commit at Step 7 squash per `/squashing-feature-history`).
2. **Task 2 (Pre-Phase-3 DirectBCGen fixes — fold into their introducing commits at Step 7):**
   - **(2a, folds into Phase 2b `ff4411e261cd`):** Gate `fn.call(...)` fast path in `DirectFuncEmitter-expr.cpp` on `!debugMode_` (matching `fn.apply(thisVal, arguments)` and IR `-O0 -Xg3` so `(native)` frames remain visible in debugger/CDP stack traces) + update `test/BCGen/HBC/Direct/call-apply-imul.js`.
   - **(2b, folds into Phase 0+1 `2bfdb148f8f1`):** Reject environment slots `> UINT16_MAX` in `DirectFuncEmitter` (`emitLoadFromEnv`, `emitStoreToEnv`, and environment creation) via `encodingOverflow_ = true` -> `"Error encoding bytecode"` instead of silently truncating `uint32_t -> uint16_t` into `LoadFromEnvironmentL`/`StoreToEnvironmentL` (`BytecodeList.def:308`). With this fix, `test/hermes/regress-lazy-hbc-fail.js` passes **unmodified** under Direct by default!
3. **Task 3 (Enable Direct by default across CLI, Embedder API, `BCProviderFromSrc`, & `hdb`):** Add `driver::shouldUseDirectBCGen()` (`CompilerDriver.{h,cpp}`), wire `tools/hermes/hermes.cpp`, flip defaults in `HBC.h`, `RuntimeConfig.h`, and `tools/hdb/hdb.cpp`, honor smart-lazy & `-Xg3` when Direct is selected, gate `!cl::BasicBlockProfiling` out of Direct, and add `DirectInfraTest` metadata tests + `test/BCGen/HBC/Direct/default-enablement.js`.
4. **Task 4 (Update affected golden tests + full ASan/Debugger, Release+JIT, and End-to-End Source-to-Result benchmarks):** Update the 18 remaining existing tests whose goldens depended on IR `-O` inlining, IR `-O0`'s spurious leaf `CreateEnvironment` allocations, or IR `-O0` post-`Call` `Mov` debugger step columns (leaving `test/hermes/regress-lazy-hbc-fail.js` untouched!); verify all 5,330+ ASan+Debugger tests, Release+JIT, and end-to-end `hermes <file>.js` speedups on Octane.

**Tech Stack:** C++17 (no exceptions/RTTI, 80-col, 2-space indent, MIT headers, doc comments), Sapling (`sl`), CMake + Ninja + Clang (`/usr/local/bin/clang.par`, `/usr/local/bin/clang++.par`), `hermes-lit` (`-j16`).

**Spec reference:** `doc/superpowers/specs/2026-12-16-direct-ast-to-hbc-design.md` (§Phase 3: Default enablement).

---

## Global Build, Test & Hygiene Constraints

1. **Out-of-tree builds only:**
   - ASan + Debug + Debugger + MemoryInstrumentation: `/tmp/sh-build-asan` (warm).
   - Release + Debugger + `HERMESVM_ALLOW_JIT=2`: `/tmp/sh-build-release` (warm).
2. **Parallelism caps:** Compile with `-- -j12`; run `hermes-lit` with `-j16`.
3. **GC safety (`gc-safe-coding`):** `Debugger::findJumpTarget` in `lib/VM/Debugger/Debugger.cpp` performs zero GC allocations (`const Inst *ip = block->getOffsetPtr(offset)` only). No other `lib/VM/` files are modified.
4. **Lean VM isolation:** Zero edits to `Bytecode.h` or `HBCStub.cpp`; `APILeanTests` must continue to build & pass.
5. **Prove-can-fail rule:** Every new fix/feature test must be proven to fail before/without the fix, then verified green after.
6. **Lint & formatting:** `arc lint` clean (0 errors, 0 warnings, 80-col) before every commit.

---

## Task 1: Fix `Debugger::findJumpTarget` Missing `OpCode::JmpTypeOfIs` (Independent Pre-Existing Bug)

**Files:**
- Modify: `lib/VM/Debugger/Debugger.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`

- [ ] **Step 1.1: Audit all jump opcodes in `include/hermes/BCGen/HBC/BytecodeList.def`**
  - Verified against `BytecodeList.def:881-1010`: every jump instruction uses `DEFINE_JUMP_LONG_VARIANT(name, nameLong)` **except** `DEFINE_OPCODE_3(JmpTypeOfIs, Addr32, Reg8, UInt16)` (`BytecodeList.def:978`), which is a standalone 32-bit jump with no short variant. (`UIntSwitchImm` and `StringSwitchImm` are multi-way switches handled separately, not single-target jumps.)
  - In `lib/VM/Debugger/Debugger.cpp:64-83` (`Debugger::findJumpTarget`): add:
    ```cpp
    case OpCode::JmpTypeOfIs: {
      return offset + ip->iJmpTypeOfIs.op1;
    }
    ```
    inside `switch (ip->opCode)` alongside `#include "hermes/BCGen/HBC/BytecodeList.def"`.
    *(Note: `ip->iJmpTypeOfIs.op1` is `int32_t` (`Addr32`), matching `ip->i##nameLong.op1` in `DEFINE_JUMP_LONG_VARIANT`!)*

- [ ] **Step 1.2: Add regression test & prove-can-fail (`unittests/API/DebuggerTest.cpp`)**
  - Add a `DirectDebuggerTest` case (e.g. `StepOverJmpTypeOfIs`) that sets a breakpoint before a computed property assignment on a `Symbol` key (`obj[Symbol.toPrimitive] = ...`, which emits `JmpTypeOfIs` over `ToPropertyKey`) and steps over it (`StepMode::Over`), verifying execution pauses on the next line rather than running past it to program exit.
  - **Prove-can-fail:** Run the new test (and `hdb -Xdirect-hbc --break-at-start < test/debugger/jump.js.step-over.debug test/debugger/jump.js`) BEFORE adding `case OpCode::JmpTypeOfIs` and confirm both FAIL (running straight to completion without stopping on line 17).
  - Apply the fix, rebuild `hdb APITests APILeanTests` in `/tmp/sh-build-asan -- -j12`, confirm BOTH `StepOverJmpTypeOfIs` and `test/debugger/jump.js` under `hdb -Xdirect-hbc` PASS!
  - Run `arc lint` clean and `sl commit` Task 1 cleanly (message noting this is a pre-existing debugger bug).

---

## Task 2: Fix DirectBCGen `!debugMode_` on `.call` & `UINT16_MAX` Environment-Slot Overflow (Fold into Introducing Commits at Step 7)

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `test/BCGen/HBC/Direct/call-apply-imul.js`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`

- [ ] **Step 2.1: Gate `fn.call(...)` fast path on `!debugMode_` (folds into Phase 2b `ff4411e261cd`)**
  - In `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp:2580`: add `!debugMode_ &&` to the `fn.call(...)` fast-path condition so under `DebugInfoSetting::ALL` (`-Xg3` / `hdb` / `DebuggerTest`), `fn.call(...)` invokes `Function.prototype.call` normally and preserves its `(native)` stack frame — matching `fn.apply(thisVal, arguments)` (`DirectFuncEmitter-expr.cpp:2526`) and matching IR `-O0 -Xg3` (which does not run `LowerBuiltinCallsOptimized`).
  - Zero impact on non-debug (`-g0` / `-g1` / `-g2`) execution speed or Octane benchmarks!
  - Add a `RUN:` line in `test/BCGen/HBC/Direct/call-apply-imul.js` dumping bytecode with `-Xdirect-hbc -O0 -eager -Xg3 -dump-bytecode` (`CHKG3`) verifying `JmpBuiltinIsNotLong` is NOT emitted under `-Xg3`.

- [ ] **Step 2.2: Reject environment slots `> UINT16_MAX` cleanly (folds into Phase 0+1 `2bfdb148f8f1`)**
  - In `DirectFuncEmitter.h`: add `bool encodingOverflow_{false};` (reset alongside emitter state in `resetForAttempt()` at `DirectFuncEmitter.cpp:783`).
  - In `DirectFuncEmitter.cpp`:
    - In `emitLoadFromEnv` (`:3593`) and `emitStoreToEnv` (`:3604`): if `slot > UINT16_MAX`, set `encodingOverflow_ = true; return;` (preventing silent `uint32_t -> uint16_t` truncation into `LoadFromEnvironmentL` / `StoreToEnvironmentL`, `BytecodeList.def:308`).
    - Also guard environment creation (`envSize > static_cast<uint32_t>(UINT16_MAX) + 1`, i.e., any allocated slot index `>= 65536` that cannot be addressed by `UInt16` env load/store opcodes!) by setting `encodingOverflow_ = true;` when materializing an environment whose slot count exceeds `UINT16_MAX + 1` (`65536` slots = indices `0..65535`).
    - In `finalizeBytecode()` (`DirectFuncEmitter.cpp:2805`, checked at `:2957` and called from `emit()` at `:500`): check `if (bcGen_.hasEncodingError() || encodingOverflow_)` and report `context_.getSourceErrorManager().error(getFuncSourceRange().Start, "Error encoding bytecode"); return false;`.
  - Add a unit test `DirectEnvSlotOverflow` in `unittests/BCGen/DirectInfraTest.cpp` compiling a debug-mode function with `65537` local variables (`var v0=0; ... var v65536=0;`) under Direct and asserting compilation fails cleanly with `"Error encoding bytecode"` (and zero silent truncation!).
  - Also verify `test/hermes/regress-lazy-hbc-fail.js` now produces `SyntaxError` under `-Xdirect-hbc`!

- [ ] **Step 2.3: Prove-can-fail & commit Task 2**
  - **Prove-can-fail (2 mutations):**
    1. Run `call-apply-imul.js` BEFORE adding `!debugMode_` → confirm `CHKG3` FAILS (seeing `JmpBuiltinIsNotLong`).
    2. Run `DirectEnvSlotOverflow` BEFORE adding `encodingOverflow_` → confirm compilation silently succeeds instead of reporting `"Error encoding bytecode"`.
  - Apply both fixes, rebuild `hermes hermesc HermesBCGenTests` in `/tmp/sh-build-asan -- -j12`, verify all 12 `test/BCGen/HBC/Direct/` lit tests + `HermesBCGenTests` pass, `arc lint` clean, and commit Task 2a and Task 2b as two clean commits so Step 7 folds each into its exact introducing commit (`ff4411e261cd` and `2bfdb148f8f1`)!

---

## Task 3: Enable Direct AST-to-HBC by Default (`CompilerDriver`, `hermes`, `HBC.h`, `RuntimeConfig.h`, `hdb`)

**Files:**
- Modify: `include/hermes/CompilerDriver/CompilerDriver.h`
- Modify: `lib/CompilerDriver/CompilerDriver.cpp`
- Modify: `tools/hermes/hermes.cpp`
- Modify: `include/hermes/BCGen/HBC/HBC.h`
- Modify: `public/hermes/Public/RuntimeConfig.h`
- Modify: `tools/hdb/hdb.cpp`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`
- Create: `test/BCGen/HBC/Direct/default-enablement.js`

- [ ] **Step 3.1: Add `driver::shouldUseDirectBCGen()` & wire `CompilerDriver.cpp` + `tools/hermes/hermes.cpp`**
  - In `include/hermes/CompilerDriver/CompilerDriver.h`: declare `bool shouldUseDirectBCGen();` with doc comment.
  - In `lib/CompilerDriver/CompilerDriver.cpp`:
    - Implement `driver::shouldUseDirectBCGen()`:
      ```cpp
      bool shouldUseDirectBCGen() {
        if (cl::Typed || cl::BytecodeFormat != cl::BytecodeFormatKind::HBC ||
            cl::CommonJS || !cl::BaseBytecodeFile.empty() ||
            cl::BasicBlockProfiling || cl::DumpTarget < DumpBytecode) {
          return false;
        }
        if (cl::DirectBCGen.getNumOccurrences() > 0) {
          return cl::DirectBCGen;
        }
        return cl::DumpTarget == Execute &&
            cl::OptimizationLevel.getNumOccurrences() == 0 &&
            cl::CustomOptimize.empty();
      }
      ```
      *(Rejecting `cl::DumpTarget < DumpBytecode` BEFORE checking `cl::DirectBCGen.getNumOccurrences() > 0` ensures `-dump-ir`, `-dump-lra`, `-view-cfg`, `-dump-ast`, and `-dump-sema` ALWAYS return `false`, so `hermes -Xdirect-hbc -Xg3 -O -dump-ir` / `-dump-lra` / `-view-cfg` never bypass `validateFlags()`!)*
    - Update `cl::DirectBCGen` description to reflect it overrides the default (`-Xdirect-hbc` / `-Xdirect-hbc=0`).
    - In `validateFlags()` (`CompilerDriver.cpp:1055`):
      ```cpp
      if (cl::Xg3 &&
          !(shouldUseDirectBCGen() &&
            cl::OptimizationLevel.getNumOccurrences() == 0) &&
          cl::OptimizationLevel == cl::OptLevel::OMax) {
        err("Error! Full debug info is not compatible with full optimization");
      }
      ```
      Allows `hermes -Xg3 foo.js` (Direct default, no `-O` requested), while `hermes -O -Xg3 foo.js`, `hermes -Xdirect-hbc -O -Xg3 foo.js`, `hermes -Xdirect-hbc -Xg3 -O -dump-ir foo.js`, `hermes -Xdirect-hbc -Xg3 -O -dump-lra foo.js`, and `hermesc -Xg3 ...` ALL retain the exact `"Error! Full debug info is not compatible with full optimization"` rejection.
    - In `createContext()` (`CompilerDriver.cpp:1272-1285`):
      ```cpp
      if (cl::BytecodeFormat != cl::BytecodeFormatKind::HBC ||
          cl::DumpTarget != Execute ||
          (!shouldUseDirectBCGen() &&
           cl::OptimizationLevel > cl::OptLevel::Og) ||
          cl::EagerCompilation) {
      ```
      so default `hermes large.js` uses smart lazy (`>= 64 KiB` files lazy, small files eager), matching `-O0` and `RuntimeConfig::SmartCompilation`, while `hermes -eager` forces eager and `hermes -lazy` forces lazy.
    - In `processSourceFiles()` (`CompilerDriver.cpp:2127`, `:2242`, `:2277`):
      - Simplify `tryDirect` to:
        ```cpp
        const bool tryDirect = shouldUseDirectBCGen() &&
            !context->getUseCJSModules() &&
            !program->getSemInfo()->hasDirectBCUnsupported &&
            hbc::isDirectBCFunctionSupported(program);
        ```
      - Defensive lazy-module IR fallback guard: if `createContext()` enabled `context->isLazyCompilation()` (because `shouldUseDirectBCGen()` was `true`) and `tryDirect` falls through to IR (e.g. a `> 64 KiB` file compiled with `hermes -parse-flow` containing a top-level Flow `TypeCastExpressionNode` `(big(): any)` and a `> 160`-byte lazy function `big()`, where `isDirectBCFunctionSupported(program)` returns `false`), `cl::OptimizationLevel` is still `OMax` (which cannot run on a lazy `Module`). Guard `:2242` and `:2277`:
        ```cpp
        } else if (context->isLazyCompilation() &&
                   cl::OptimizationLevel > cl::OptLevel::Og) {
          runDebugOptimizationPasses(*M);
        } else {
          switch (cl::OptimizationLevel) { ... }
        }
        ```
        and `genOptions.optimizationEnabled = !context->isLazyCompilation() && cl::OptimizationLevel > cl::OptLevel::Og;` (matching `setFlagDefaults()`'s `Og` clamp at `:1022-1024`).
    - In `tools/hermes/hermes.cpp:143` and `:241`: replace `.withDirectBCGen(cl::DirectBCGen)` with `.withDirectBCGen(driver::shouldUseDirectBCGen())`.

- [ ] **Step 3.2: Flip defaults in `HBC.h`, `RuntimeConfig.h`, and `tools/hdb/hdb.cpp`**
  - `include/hermes/BCGen/HBC/HBC.h:80`: `bool directBCGen{true};`
  - `public/hermes/Public/RuntimeConfig.h:169`: `F(constexpr, bool, DirectBCGen, true)`
  - `tools/hdb/hdb.cpp:148`: `bool directBCGen{true};` and parse `--Xno-direct-hbc` / `-Xdirect-hbc=0` / `--Xdirect-hbc=0` (`result.directBCGen = false;`) alongside `-Xdirect-hbc` / `--Xdirect-hbc` (`result.directBCGen = true;`).

- [ ] **Step 3.3: Add observable default-enablement tests (`unittests/BCGen/DirectInfraTest.cpp` & `test/BCGen/HBC/Direct/default-enablement.js`) & prove-can-fail**
  - **C++ metadata tests (`unittests/BCGen/DirectInfraTest.cpp`):**
    - Assert `CompileFlags{}.directBCGen == true` and `RuntimeConfig::Builder().build().getDirectBCGen() == true`.
    - Call `BCProviderFromSrc::create(...)` with default `CompileFlags{}` (both eager and `lazy = true` with `preemptiveFileCompilationThreshold = 0`) and assert `bcProvider->getBytecodeModule()->isDirectMode() == true`.
    - Call `BCProviderFromSrc::create(...)` with `runOptimizationPasses` non-empty and assert `isDirectMode() == false` (optimization stays on IR).
    - Call `BCProviderFromSrc::create(...)` with `flags.directBCGen = false` and assert `isDirectMode() == false`.
    - Execute global and direct `eval(...)` inside `vm::Runtime::create(RuntimeConfig::Builder().build())` and assert the newly created eval `RuntimeModule`'s `BCProviderFromSrc` has `getBytecodeModule()->isDirectMode() == true` (and `withDirectBCGen(false)` produces `isDirectMode() == false`).
  - **CLI & runtime lit tests (`test/BCGen/HBC/Direct/default-enablement.js`):**
    1. **Default `hermes` eager & `-lazy` Direct routing (observable via `-ftime-report` + non-inlined stack):**
       - `hermes -ftime-report` and `hermes -lazy -ftime-report` produce ZERO `HBC Lowering` / `Debug opts` IR pass-manager tables (Direct skips IR!), AND `HermesInternal.getCallStack()` shows non-inlined closure frame.
       - `hermes -Xdirect-hbc=0 -ftime-report`, `hermes -O -ftime-report`, `hermes -O0 -ftime-report`, and `hermes -Og -ftime-report` all emit `HBC Lowering` (confirming opt-out and explicit `-O*` stay strictly on IR).
    2. **Eval execution & metadata verification:**
       - `unittests/BCGen/DirectInfraTest.cpp` (`DirectEvalDefaultRouting`): executes both global `eval("function g() { return 1; } g();")` and local `eval(...)` inside `vm::Runtime::create(RuntimeConfig::Builder().build())`, inspecting the created eval `RuntimeModule`'s `BCProviderFromSrc::getBytecodeModule()->isDirectMode() == true`, and repeating with `.withDirectBCGen(false)` asserting `isDirectMode() == false`.
       - `test/BCGen/HBC/Direct/default-enablement.js`: verifies global & direct `eval(...)` execute cleanly under default `hermes`, `hermes -Xdirect-hbc=0`, and `hermes -O0`.
    3. **Unmasked `-Xg3` flag-validation tests:**
       - `hermes -Xg3` works directly without error.
       - `hermes -O -Xg3` exits non-zero with `"Error! Full debug info is not compatible with full optimization"`.
       - `hermes -Xdirect-hbc -Xg3 -dump-ir` (**without `-O`**) exits non-zero with `"Error! Full debug info is not compatible with full optimization"` (pins `cl::DumpTarget < DumpBytecode` in `shouldUseDirectBCGen()` without being masked by `-O`!).
       - `hermes -Xdirect-hbc -O -Xg3` (**in Execute mode**) exits non-zero with `"Error! Full debug info is not compatible with full optimization"` (pins `cl::OptimizationLevel.getNumOccurrences() == 0` in `validateFlags()` without being masked by `DumpTarget < DumpBytecode`!).
       - `hermes -Xdirect-hbc -Xg3 -O -dump-lra` exits non-zero with the same error.
    4. `hermesc -dump-bytecode` stays on IR `-O` by default (`-Xdirect-hbc` opts in).
    5. `hermes -basic-block-profiling -ftime-report` falls back cleanly to IR (`HBC Lowering` present).
    6. **Verified lazy-fallback regression (`-parse-flow` `TypeCastExpression`):** a file with a `> 160`-byte lazy function `big()` and top-level `var y = (big(): any);` run under `hermes -parse-flow -lazy` (and padded `> 64 KiB` under default `hermes -parse-flow`) falls back to IR `-Og` cleanly without hitting `-O` on a lazy `Module`.
  - **Prove-can-fail (5 independent, unmasked mutations):**
    1. Temporarily flip `shouldUseDirectBCGen()` default return to `false` → verify `hermes -ftime-report` & `hermes -lazy -ftime-report` (`HBC Lowering` absent) FAIL.
    2. Temporarily flip `RuntimeConfig::DirectBCGen` default back to `false` → verify `DirectEvalDefaultRouting` eval-module `isDirectMode() == true` assertion FAILS.
    3. Temporarily flip `CompileFlags::directBCGen` default back to `false` → verify `DirectInfraTest` default eager & lazy `BCProviderFromSrc::create` `isDirectMode() == true` assertions FAIL.
    4. Temporarily remove `cl::DumpTarget < DumpBytecode` from `shouldUseDirectBCGen()` → verify `hermes -Xdirect-hbc -Xg3 -dump-ir` (without `-O`) FAILS to reject.
    5. Temporarily remove `cl::OptimizationLevel.getNumOccurrences() == 0` from `validateFlags()` → verify `hermes -Xdirect-hbc -O -Xg3` (Execute mode) FAILS to reject.
  - Restore all mutations, rebuild `hermes hermesc hdb HermesBCGenTests APILeanTests` in `/tmp/sh-build-asan -- -j12`, verify all tests pass, `arc lint` clean, and `sl commit` Task 3!

---

## Task 4: Update Affected Golden Tests + Full Verification & Release End-to-End Benchmarks

**Files:**
- Modify: `test/hermes/call-stack.js`
- Modify: `test/SourceMap/symbolicator-test.sh`
- Modify: `unittests/VMRuntime/StackTracesTreeTest.cpp`
- Modify: `unittests/VMRuntime/HeapSnapshotTest.cpp`
- Modify: 12 `test/debugger/*.js` golden step tests (`accessor.js`, `debugger-opcode-on-call-stepping.js`, `debugger-opcode-on-ret.js`, `debugger-opcode-on-ret-stepping.js`, `exec-captured-state.js`, `forEach-step-out.js`, `lazy-step.js`, `step-in.js`, `step-out.js`, `step-out-breakpoint.js`, `step-out-rec.js`, `step-out-to-primitive.js`)

- [ ] **Step 4.1: Update the 2 non-debugger lit tests**
  - `test/hermes/call-stack.js`: add `-O` to the `%hermes` `RUN:` line (matching `%shermes`'s `-O` inlined call-stack expectation).
  - `test/SourceMap/symbolicator-test.sh`: update `"default"` subtest to test both `unoptimized` (`-O0`) and `direct` (`-Xdirect-hbc`, proving Direct's `-output-source-map` matches Direct's debug-info stack trace!) alongside `optimized` (`-O`) and `formatter_optimized`.
  - *(Verify `test/hermes/regress-lazy-hbc-fail.js` passes **unmodified** via Task 2.2's `UINT16_MAX` env-slot overflow check!)*

- [ ] **Step 4.2: Update the 4 allocation-trace / heap-snapshot C++ unit tests**
  - `unittests/VMRuntime/StackTracesTreeTest.cpp` (`BasicOperation`, `MultipleAllocationsMergeInTree`) and `unittests/VMRuntime/HeapSnapshotTest.cpp` (`AllocationTraces`, `TwoPathsToFunction`): update expected trace trees / node IDs to reflect DirectBCGen omitting IR `-O0`'s spurious leaf `CreateEnvironment` prologue allocations (verifying every real JS allocation frame & `file:line:col` is preserved accurately).

- [ ] **Step 4.3: Update the 12 `test/debugger/*.js` stepping expectations**
  - Inspect each of the 12 `test/debugger/*.js` files and update its golden stepping line/column assertions to reflect DirectBCGen's cleaner stepping (no duplicate post-`Call` `Mov` stop, explicit closing-brace/semicolon `Ret` loc, hoisted `LoadConstUndefined`, fused `JNotEqualLong`), verifying every test still validates its intended stepping mechanic!

- [ ] **Step 4.4: Full Verification Matrix & End-to-End "From Source" Release Benchmarks**
  - **ASan + Debug + Debugger + MemoryInstrumentation (`/tmp/sh-build-asan`):**
    - Rebuild all `check-hermes` dependencies (`-- -j12`).
    - Run ALL **5,330+** tests via `hermes-lit -sv -j16`: require **0 unexpected failures** (including `APILeanTests`, `HermesASTTests`, `HermesBCGenTests`, `HermesVMRuntimeTests`, `APITests`, all `test/debugger/`, all `test/SourceMap/`, all `test/BCGen/HBC/Direct/`).
  - **Release + `HERMESVM_ALLOW_JIT=2` (`/tmp/sh-build-release`):**
    - Rebuild `hermes hermesc hbcdump -- -j12`.
    - Run all non-`hdb` `test/BCGen/HBC/Direct/*.js` with `-Xjit=force`: require 100% pass.
    - Benchmark **End-to-End "Run JS Directly From Source"** (`hermes <file>.js` NEW DEFAULT vs `hermes -O <file>.js` OLD DEFAULT vs `hermes -O0 <file>.js`, 3-run median) on Octane workloads (`richards`, `deltablue`, `crypto`, `raytrace`, `box2d`, `gbemu`, `pdfjs`, `mandreel`, `typescript`, `zlib`) — reporting compile+execute wall-clock speedup directly!
  - Run `arc lint` clean and `sl commit` Task 4!
