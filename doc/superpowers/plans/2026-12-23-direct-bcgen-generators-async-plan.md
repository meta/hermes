# DirectBCGen Support for Generators and Async Functions — Implementation Plan

> **For agentic workers:** Follow `plan-review-build-squash` task-by-task with independent spec + quality reviews per task, proving every new test can fail before accepting it.

**Goal:** Implement native single-pass Direct AST-to-HBC (`-Od`) emission for sync generators (`function*`), async functions (`async function`, `async () =>`, async methods), transformed and lazy async generators (`async function*`), `yield`, `yield*`, `await`, and `for await (... of ...)` — eliminating the last JS language fallback from `DirectBCGen` to the IR pipeline with zero VM C++, GC, JIT, or bytecode-format changes.

**Architecture:** Add `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp` (registered in `lib/BCGen/HBC/CMakeLists.txt` and automatically globbed by `BUCK:659`) plus targeted extensions to `DirectFuncEmitter.{h,cpp}`, `DirectFuncEmitter-{stmt,expr,class}.cpp`, `DirectBCGen.{h,cpp}`, `SemanticResolver.cpp`, `SemContext.{h,cpp}`, `HBC.cpp`, `BCProviderFromSrc.cpp`, and `CompilerDriver.cpp`. Keep `DirectFuncKind::Regular` for source AST functions and introduce an orthogonal `DirectGenRole { None, GeneratorOuter, AsyncOuter, GeneratorInner }`, an immutable `DirectGeneratorLayout` computed once before emitting `inner` synchronously ahead of `outer`'s `LiteralBufferSnapshot`, a dedicated fixed `genScratchReg_` for dispatch, a unified single-body cleanup state machine (`O(N)` code size via private `(finKind_T, finVal_T)` slots + global `L_transferDispatch`), native `IteratorBegin`/`IteratorNext`/`IteratorClose` for sync `for-of`/`ArrayPattern`, `yield*` with intrinsic `Symbol.iterator`, `for-await-of` with post-await `EnsureObject` and `emitAsyncIteratorCloseSlow`, and full `-Xg3` debugger support (`ScopedSyntheticGenCode`, outer-before-inner `StagedDebugData`, `statement = 0` on `L_dispatch` `AsyncBreakCheck` and cold `Throw`s).

**Tech Stack:** C++17 (no exceptions/RTTI, 80-col, 2-space indent, MIT headers, doc comments), Sapling (`sl`), CMake + Ninja + Clang (`/usr/local/bin/clang.par`, `/usr/local/bin/clang++.par`), Buck2, GoogleTest, `check-hermes` (`-DHERMES_TEST_EXTRA_ARGS=-j16`).

**Spec reference:** `doc/superpowers/specs/2026-12-23-direct-bcgen-generators-async-design.md` (approved by both Codex and Opus 5.6; §8.3/§9.1 simplified to uniform native `IteratorBegin`/`IteratorNext`/`IteratorClose` with VM `%ArrayIteratorPrototype%` limitation tracked in `dz` issue `01a2a5a8-d486-7bc7-9cea-a4bd2a01efde`).

---

## Global Build, Test & Hygiene Constraints

1. **Out-of-tree build directories (never inside EdenFS):**
   - **ASan + Debug + Debugger + MemoryInstrumentation + JIT (`/tmp/sh-gen-asan`):**
     `cmake -S xplat/static_h -B /tmp/sh-gen-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS="-O1" -DCMAKE_C_FLAGS="-O1" -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2 -DHERMES_TEST_EXTRA_ARGS=-j16 -DCMAKE_C_COMPILER=/usr/local/bin/clang.par -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`
   - **Direct-OFF functional gate (`/tmp/sh-gen-off`):**
     `cmake -S xplat/static_h -B /tmp/sh-gen-off -G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=OFF -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_TEST_EXTRA_ARGS=-j16 -DCMAKE_C_COMPILER=/usr/local/bin/clang.par -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`
   - **Release ON (`/tmp/sh-gen-release-on`) & Release OFF (`/tmp/sh-gen-release-off`) for Task 6 Callgrind & `.text` gate** (compared against pre-Task-1 commit `2861a404f1b6`):
     `-G Ninja -DCMAKE_BUILD_TYPE=Release -DHERMES_ENABLE_DEBUGGER=ON -DHERMESVM_ALLOW_JIT=2 -DHERMES_ENABLE_DIRECT_BCGEN={ON,OFF} -DCMAKE_C_COMPILER=/usr/local/bin/clang.par -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`.
2. **Exact CMake test executables & lit invocations:**
   - Unit tests: `/tmp/sh-gen-asan/unittests/BCGen/HermesBCGenTests`, `/tmp/sh-gen-asan/unittests/API/APITests`, `/tmp/sh-gen-asan/unittests/API/APILeanTests`, `/tmp/sh-gen-asan/unittests/AST/HermesASTTests` (Buck target: `buck2 test fbsource//xplat/static_h:HermesUnitTests`).
   - Lit: `ninja -C /tmp/sh-gen-asan -j16 check-hermes` (configured with `-DHERMES_TEST_EXTRA_ARGS=-j16`, optionally scoped with `LIT_FILTER=...`; NEVER run bare `hermes-lit` and NEVER run under `ulimit -s unlimited`).
3. **Lean VM isolation:** `Bytecode.h`, `DebugInfo.{h,cpp}`, `BCProvider.cpp`, and `HBCStub.cpp` must never include IR/Sema headers; verify `APILeanTests` builds & passes.
4. **Zero VM C++ changes:** No files under `lib/VM/` or `include/hermes/VM/` are modified.
5. **Per-task prove-can-fail:** Every task (Tasks 1–6) enables and runs real tests exercising the new code (using `DirectGeneratorMode::ForceNative` during Tasks 2–4 before flipping default routing in Task 5), proving each test fails when its code is broken before passing green.
6. **Lint:** Run `arc lint` clean before every commit.

---

## Task 1: Foundation — `DirectGenRole`, `computeDirectFuncKind` Precedence, Immutable `DirectGeneratorLayout`, `LoopEnvDesc`/`LoopEnvRegs` Split, `SurroundingTry`/`GotoLabel` Extensions, Opcode Helpers, & Atomic Test Hooks

**Files:**
- Modify: `include/hermes/BCGen/HBC/DirectBCGen.h`
- Modify: `lib/BCGen/HBC/CMakeLists.txt`
- Modify: `lib/BCGen/HBC/BytecodeDisassembler.cpp`
- Modify: `tools/hbc-attribute/hbc-attribute.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-class.cpp`
- Create: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`
- Modify: `lib/CompilerDriver/CompilerDriver.cpp`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`

*(Note: Default generator/async routing remains on IR until Task 5; Tasks 2–4 exercise native emission directly via `DirectGeneratorMode::ForceNative`.)*

- [ ] **Step 1.1: Add `DirectGenRole`, `CleanupEntryState`, `SurroundingTry` (with catch-only inheritance), `GotoLabel`, & `transferTargets_` declarations**
  - In `DirectFuncEmitter.h`:
    - Add `enum class DirectGenRole : uint8_t { None, GeneratorOuter, AsyncOuter, GeneratorInner };` and `DirectGenRole genRole = DirectGenRole::None;` on `DirectPendingFunc` and `DirectFuncEmitter`, plus helpers `isGeneratorOuter()`, `isAsyncOuter()`, `isAnyGeneratorOuter()`, `isGeneratorInner()`, and `isFromAsyncFunction() const { return ESTree::isAsync(funcNode_); }`.
    - Add `const DirectGeneratorLayout *genLayout_{nullptr}` and `DirectBatchTransaction::StagedFunctionDebugData *deferredDebugData_{nullptr}` on `DirectFuncEmitter`, plus constructor overload `DirectFuncEmitter(DirectModuleContext &modCtx, const DirectPendingFunc &pending, const DirectGeneratorLayout *genLayout, DirectBatchTransaction::StagedFunctionDebugData *deferredDebugData = nullptr)`.
    - Define `struct CleanupEntryState` BEFORE `SurroundingTry`:
      ```cpp
      struct CleanupEntryState {
        sema::LexicalScope *lexScope{nullptr};
        DirectScopeID directScopeID{kInvalidDirectScopeID};
        uint32_t envReg{kInvalidReg};
        uint32_t envDepth{0};
        size_t envStackSize{0};
      };
      ```
    - Extend `SurroundingTry` (`DirectFuncEmitter.h:815-830`) using existing sentinels (`UINT32_MAX` for invalid slot per `DirectMeta.h:47-57`; `DirectLabel::kUnbound` per `DirectFuncEmitter.h:264-269`): `uint32_t cleanupDepth{0}`, `SurroundingTry *parentCleanup{nullptr}`, `SurroundingTry *nearestCleanup{nullptr}`, `DirectLabel *genReturnTarget{nullptr}`, `uint32_t finKindSlot{UINT32_MAX}`, `uint32_t finValSlot{UINT32_MAX}`, `DirectLabel *finBodyLabel{nullptr}`, `DirectLabel *genReturnLabel{nullptr}`, `CleanupEntryState savedEntryState{}`, `bool hasFinEntryTdz{false}`, `TdzStateMap finEntryTdz{}`.
    - In `enterTry` (`DirectFuncEmitter.cpp:4845-4860`), wire catch-only inheritance right now: when `isGeneratorInner()` and `!T.finBodyLabel` **and `T.outer != nullptr`** (preserving caller-initialized `genOuterTry_.genReturnTarget = &L_completeReturn` when `T.outer == nullptr`, and staying null-safe for ordinary non-generator functions!), set `T.nearestCleanup = T.outer->nearestCleanup`, `T.parentCleanup = T.nearestCleanup`, `T.cleanupDepth = T.nearestCleanup ? T.nearestCleanup->cleanupDepth : 0`, and `T.genReturnTarget = T.outer->genReturnTarget` (so Task 2's `try { yield 1 } catch {}` never dereferences null!).
    - Extend `GotoLabel` (`DirectFuncEmitter.h:842-847`) with `uint32_t labelIndex{UINT32_MAX}`, `uint32_t breakCleanupDepth{0}`, `uint32_t continueCleanupDepth{0}`, `DirectLabel *continueTrampolineLabel{nullptr}`.
    - Add `struct TransferTargetEntry { uint32_t transferID{0}; uint32_t targetCleanupDepth{0}; offset_t resolvedOffset{DirectLabel::kUnbound}; };`, helper `static uint64_t packTransferKey(uint32_t labelIndex, bool isContinue) { return (uint64_t(labelIndex) << 1) | uint64_t(isContinue ? 1 : 0); }`, and **`llvh::DenseMap<uint64_t, TransferTargetEntry> transferTargets_{}`** (avoiding `DenseMapInfo<bool>`, which `llvh` does not define!) + `llvh::SmallVector<uint64_t, 8> transferTargetOrder_{}` on `DirectFuncEmitter`.
    - Reset ALL generator attempt state cleanly in `resetForAttempt()` (`DirectFuncEmitter.cpp:792-854`): `maxSpillSlots_ = 0`, `liveTempRegs_.clear()`, `activeFixedRegs_.clear()`, `genResumeLabels_.clear()`, `transferTargets_.clear()`, `transferTargetOrder_.clear()`, `iterResultShapes_[0/1].valid = false`, `genOuterTry_ = SurroundingTry{}`, `genScratchReg_ = kInvalidReg`, `actionReg_ = kInvalidReg`, `valueReg_ = kInvalidReg`.

- [ ] **Step 1.2: Fix `computeDirectFuncKind` async-first precedence (`Spec §3`)**
  - In `DirectFuncEmitter.cpp:291-299`: check `if (ESTree::isAsync(fn)) return FuncKind::Async;` **before** `if (ESTree::isGenerator(fn)) return FuncKind::Generator;` (matching `ESTreeIRGen-func.cpp:104-110, 143-151` for lazy `async function*` stubs and any residual untransformed `_async && _generator` nodes).

- [ ] **Step 1.3: Add thread-safe tri-state generator mode, atomic `DirectBatchStats`, & guarded `-Xdirect-force-fallback-generators` (`Spec §10.3, §11.1`)**
  - In `include/hermes/BCGen/HBC/DirectBCGen.h` & `DirectBCGen.cpp` (under `#ifdef HERMES_ENABLE_DIRECT_BCGEN`, available in both Debug and Release builds):
    - `enum class DirectGeneratorMode : uint8_t { Default, ForceFallback, ForceNative };` backed by `std::atomic<uint8_t>` (`memory_order_relaxed`): `setDirectGeneratorModeForTest(DirectGeneratorMode)` / `getDirectGeneratorModeForTest()`.
    - `struct DirectBatchStats { uint64_t fallbackReservations = 0; uint64_t outerWideRetries = 0; uint64_t innerWideRetries = 0; };` backed by relaxed `std::atomic<uint64_t>` counters + `resetDirectBatchStatsForTest()` / `getDirectBatchStatsForTest()`.
    - Increment `fallbackReservations` at ALL three `tx.pendingFallbacks.push_back(...)` sites (`DirectBCGen.cpp`, `DirectFuncEmitter.cpp`, and `DirectFuncEmitter-class.cpp:276`).
    - In `isDirectBCFunctionSupported` (`DirectBCGen.cpp:1050-1193`) and `DirectBCGen.cpp:1138`: when `ForceFallback`, return `false` for `isGenerator || isAsync`; when `ForceNative`, bypass `hasDirectBCUnsupported` and allow generators/async/yield/await/`for-await` so Tasks 2–4 can test native emission immediately!
  - In `lib/CompilerDriver/CompilerDriver.cpp` (guard BOTH `cl::opt<bool>` registration AND invocation with `#ifdef HERMES_ENABLE_DIRECT_BCGEN`): add hidden `-Xdirect-force-fallback-generators`, calling **`hbc::setDirectGeneratorModeForTest(hbc::DirectGeneratorMode::ForceFallback)`** (fully qualified `hbc::DirectGeneratorMode`!) and keeping it active across execution (`tools/hermes/hermes.cpp:315-319`, so lazy compilation during execution also uses forced fallback). Verify `HERMES_ENABLE_DIRECT_BCGEN=OFF` compiles cleanly with no unresolved symbol or advertised option!

- [ ] **Step 1.4: Add `emitCreateGenerator`, `emitEnsureObject`, & `emitMakeIterResult` helpers (`Spec §2, §6.3`)**
  - Reuse existing `emitPutOwnBySlotIdx(uint32_t, uint32_t, uint8_t)` (`DirectFuncEmitter.h:2056-2063` — do NOT redeclare it!).
  - Fix `BytecodeDisassembler.cpp:493-515` AND `tools/hbc-attribute/hbc-attribute.cpp:371` for singleton (`0..0`) and backward `UIntSwitchImm` jump tables (required for Debug `-dump-bytecode` and `hbc-attribute` on `L_dispatch` and single-target `L_transferDispatch`): change `assert(start < end)` → `assert(start <= end)` in both files (`Interpreter.cpp:3094-3115` and `JIT/DiscoverBB.cpp:50-66` already support inclusive singleton ranges), and decode jump-table displacements in `BytecodeDisassembler.cpp:505-515` as **signed `int32_t`** (`const int32_t *` / `static_cast<int32_t>`) before pointer arithmetic (`inst + jumpTargetOffset`, matching `Interpreter.cpp:3111-3114` and `JitCompiler.cpp:1060-1062` so negative backward offsets don't wrap to huge 64-bit addresses in pretty disassembly!). Add a disassembler unit test in `DirectInfraTest.cpp` covering singleton (`0..0`) and backward `UIntSwitchImm` targets.
  - Add `emitCreateGenerator(uint32_t dst, uint32_t envReg, uint32_t funcID)` in `DirectFuncEmitter.{h,cpp}` branching on `funcID <= UINT16_MAX`:
    - `funcID <= UINT16_MAX`: `emitOut1In1Imm(packOpSpec(CreateGeneratorOp, kDbgThrowForce, 2), dst, envReg, funcID)`
    - else: `emitOut1In1Imm(packOpSpec(CreateGeneratorLongIndexOp, kDbgThrowForce, 4), dst, envReg, funcID)`
    (matching `DirectFuncEmitter.h:1445-1453`, `BytecodeInstructionGenerator.h:31-38`, and `DirectFuncEmitter.cpp:4322-4340`).
  - Add `emitEnsureObject(uint32_t valReg, llvh::StringRef errorMsg)` in `DirectFuncEmitter-gen.cpp` calling `HermesBuiltin_ensureObject` (`ESTreeIRGen.cpp:791-796`, `HermesBuiltin.cpp:168-174`) with a **separate discard destination** so `valReg` is never overwritten with `undefined`.
  - Add `emitMakeIterResult(uint32_t dstReg, uint32_t valReg, bool done)` in `DirectFuncEmitter-gen.cpp` with **`assert(dstReg != valReg && "emitMakeIterResult overwrites dst before reading val")`** using `modCtx_.bm.appendObjectLiteralBuffer(...)` (`Bytecode.h:630-641`) + cached `{shapeIdx, valOff}` pairs (cleared in `resetForAttempt()`) + `NewObjectWithBuffer[Long]` + existing `emitPutOwnBySlotIdx(dstReg, valReg, 0)`.

- [ ] **Step 1.5: Split `LoopEnvInfo` into `LoopEnvDesc` + per-attempt `LoopEnvRegs` (with `forVarOuterStorage`) & implement immutable `DirectGeneratorLayout` prepass (`Spec §4`)**
  - Split `LoopEnvInfo` (`DirectFuncEmitter.h:780-808`) into immutable `LoopEnvDesc` (scopes, depths, sizes, `forVarCopies` `[decl, innerEnvSlot, initialOuterStorage]`, `scopedCarryDecls`) and per-attempt mutable `LoopEnvRegs` (`envReg`, `outerEnvReg`, `scopedFirstReg`, `scopedCarryRegs`, **`llvh::SmallVector<DeclStorage, 4> forVarOuterStorage`** so ordinary non-debug `for (let ...)` loops keep assigning fresh `LocalReg`s at `DirectFuncEmitter.cpp:2084-2096` and reading them at `DirectFuncEmitter-stmt.cpp:618-623, 659-662`!), migrating all `DirectFuncEmitter.cpp` and `DirectFuncEmitter-stmt.cpp` (`:456-461, 595-657`) consumers atomically!
  - Define immutable `DirectGeneratorLayout` in `DirectFuncEmitter.h` and implement `buildGeneratorLayout()` in `DirectFuncEmitter-gen.cpp`:
    - Forces ALL user declarations to `DeclStorage::Kind::EnvSlot`: sets `materializeRoot_ = true` (`DirectFuncEmitter.cpp:1422-1424`), `forceAllEnv = true` (`:1435, 1688, 2028-2054, 2066-2078`), and creates outer header env for `ForBodyEnv` loops iff `forBodyHeadScope && scopeOwner_.lookup(forBodyHeadScope) == loopNode && scopeHasAllocatableDecls(forBodyHeadScope, kw_)` (updating BOTH `:1378-1380` AND `:1613-1675`).
    - Computes `bool hasSuspensions` (true iff any `YieldExpression`, `AwaitExpression`, or `ForOfStatement._await` appears inside `funcNode`, stopping at nested function boundaries).
    - Computes `TdzStateMap initialBodyTdz` statically, keyed by **`packPhysicalBindingID(const DeclStorage &)`** (`DirectFuncEmitter.h:1302-1306`), restricted strictly to declarations present in `layout.envDeclStorage` (skipping special `arguments` at `SemContext.cpp:198-203` and Flow `this` which have no physical `DeclStorage`, never manufacturing a default `DeclStorage`!): seeds `semInfo_->getParameterScope()->decls` (`Parameter` → `DefInit`) AND `semInfo_->getFunctionBodyScope()->decls` (under `enableTDZ_`: `Let`/`Const`/`Class` → `Uninit`; `Var` — which includes top-level function declarations per `SemanticResolver.cpp:2440-2447` — → `DefInit`).
    - Allocates hidden slots in `genEnv` past `numVisibleSlots`: `stateSlot`, `resumeIdxSlot`, `handoffValSlot`, non-arrow `$this`, optional non-arrow `$newTarget`, non-arrow `$arguments` (allocated iff `!isArrow && (semInfo_->usesArguments || semInfo_->containsArrowFunctionsUsingArguments || anyLocalEval || debugMode_)`, Spec §5.1 step 3!), async `$rawParam[0..K-1]` (skipping Flow `this`) + optional `$rawRest`, per-cleanup `(finKindSlot, finValSlot)` map (`cleanupSlots` for every `TryStatement` with `_finalizer`, `ForOfStatement`, and `ArrayPattern`), and `spillBaseSlot == fixedEnvSize`.
    - Validates `fixedEnvSize <= 65536` with `uint64_t` arithmetic; on overflow, reports directly via `context_.getSourceErrorManager().error(getFuncSourceRange().Start, "Error encoding bytecode")` (NOT `stageError()`).
  - Add unit tests in `DirectInfraTest.cpp` (setting `CompileFlags::enableAsyncGenerators = true` for the lazy `async function*` header parity test asserting `FuncKind::Async`, and verifying `DirectBatchStats::fallbackReservations` increments on fallback).
  - Build & run `/tmp/sh-gen-asan/unittests/BCGen/HermesBCGenTests --gtest_filter="DirectInfraTest.*"` AND verify `/tmp/sh-gen-off` (`HERMES_ENABLE_DIRECT_BCGEN=OFF`) builds cleanly and passes `check-hermes`; prove tests fail when broken; commit Task 1.

---

## Task 2: Outer/Inner Emission Lifecycle, Role-Aware Headers, Entry/Exit State Machine, `yield`, & Spill/Reload Protocol

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`

- [ ] **Step 2.1: Synchronous inner-before-outer lifecycle, role-aware headers, & Direct inner naming (`Spec §3`)**
  - Add `Identifier makeDirectAnonName(llvh::StringRef base)` on `DirectFuncEmitter` producing `?anon_0_<base>` / `?anon_0_` (matching `ESTreeIRGen-func.cpp:53-57, 621, 752` and `test/debugger/step-in-async.js:26`).
  - Make `buildFunctionHeader` and `countExpectedArgumentsIncludingThis` (`DirectFuncEmitter.cpp:2806-2846`) role-aware: for `GeneratorInner`, explicitly stamp **`FuncKind::Normal`**, **`ProhibitInvoke::Construct`**, and **`ParamCount = 3`** (`this`, `action`, `value`)! Skip `recordFunctionSource` when `isGeneratorInner()` (`DirectFuncEmitter.cpp:511-514`).
  - Replace the unconditional `prepassEnvScopes()` in `DirectFuncEmitter::emit()` (`DirectFuncEmitter.cpp:470-478`) with explicit role dispatch so ONLY **one** generator root scope is ever created across both inner and outer retries:
    - `DirectGenRole::None`: calls `prepassEnvScopes()` as before.
    - `DirectGenRole::GeneratorInner`: skips `prepassEnvScopes()`, seeds ALL prepass-derived members from `*genLayout_` (`scopeOwner_`, `loopPreOrder_`, `loopOwnedScopes_`, `loopEnvDescs_`, `envDeclStorage_`, `classMetaMap_`, `objHomeObjectSlots_`, `materializeRoot_ = true`, `rootDirectScopeID_ = genLayout_->genScopeID`, `ownsArgumentsSlot_ = false`), and writes debug data into `*deferredDebugData_` when non-null instead of pushing to `modCtx_.tx.stagedDebugData` directly.
    - `DirectGenRole::GeneratorOuter` / `DirectGenRole::AsyncOuter`: skips `prepassEnvScopes()` and instead runs:
      1. Build immutable `DirectGeneratorLayout` once (returning `nullptr` on `fixedEnvSize > 65536` with direct `SourceErrorManager::error`), and seed `outer`'s prepass-derived members from `layout`.
      2. Reserve `innerFuncID = modCtx_.bm.getNumFunctions(); modCtx_.bm.addFunction();`.
      3. Construct `DirectPendingFunc innerPending` explicitly with `kind = DirectFuncKind::Regular`, `genRole = DirectGenRole::GeneratorInner`, `funcID = innerFuncID`, `funcNode = funcNode_`, `parentNode = parentNode_`, `overrideSourceRange = getFuncSourceRange()` (`getFuncSourceRange()` already prioritizes `overrideSourceRange_` at `DirectFuncEmitter.cpp:380-385`), `incomingEnvDepth = layout.genEnvDepth`, `parentDirectScopeID = layout.genScopeID`, **`parentScopeTable = &modCtx_.scopeTable`**, `incomingCapturedState = curCapturedState_`, `isGlobalProgram = false`, `isEval = false`, `isLazyRoot = false`, `isLazyStub = false`, and `originalName` (`originalName_.isValid() ? originalName_ : makeDirectAnonName("")` for sync generator; `makeDirectAnonName(originalName_.isValid() ? originalName_.str() : "")` for async).
      4. Run `innerEmitter.emit()` synchronously with `&layout` and `&innerDebugData` **before** taking `outer`'s `LiteralBufferSnapshot` and retry loop; **`if (!innerBcFunc) return nullptr;`** immediately!
      5. Stage `innerBcFunc` via C++17 aggregate `modCtx_.tx.stagedFunctions.push_back(DirectBatchTransaction::StagedFunction{innerFuncID, std::move(innerBcFunc)})`.
      6. Separate arithmetic from overflow check:
         ```cpp
         const uint64_t totalSlots = uint64_t(layout.fixedEnvSize) +
             uint64_t(innerEmitter.getMaxSpillSlots());
         if (totalSlots > 65536) {
           context_.getSourceErrorManager().error(
               getFuncSourceRange().Start, "Error encoding bytecode");
           return nullptr;
         }
         ```
      7. Reacquire `DirectScopeTable::ScopeEntry &entry = modCtx_.scopeTable.scopes[layout.genScopeID - 1]` by index, append `maxSpill` `nullptr`s to `entry.slotDecls`, update `entry.envSize = static_cast<uint32_t>(totalSlots)`, and save `finalGenEnvSize_ = entry.envSize`.
      8. Take `outer`'s `LiteralBufferSnapshot`, emit `outer` (normal → wide retry incrementing `outerWideRetries`, while `inner` increments `innerWideRetries`), stage `outer`'s `StagedFunctionDebugData`, and **then** append `innerDebugData` into `modCtx_.tx.stagedDebugData` (`outerFuncID < innerFuncID`).
  - Wire role selection in `emitClosureForNode` (`DirectFuncEmitter.cpp:3786-3848`) and `generateBytecodeFunctionLazyDirect` (`DirectBCGen.cpp:1286-1299`) with **async-first precedence** (`isAsync` → `AsyncOuter`, else `isGenerator` → `GeneratorOuter`).

- [ ] **Step 2.2: `emitGeneratorOuterBody()` & `emitAsyncOuterBody()` on `DirectFuncEmitter` (`Spec §5`)**
  - In `assignFixedRegisters()` (`DirectFuncEmitter.cpp:1941-1995`) for non-arrow `GeneratorOuter` / `AsyncOuter`:
    - Allocate canonical short `argsReg_` **whenever the outer owns an `$arguments` slot** (covering `usesArguments`, `containsArrowFunctionsUsingArguments`, `anyLocalEval`, AND `debugMode_` — fixing `function* g(){ eval("1"); yield 1 }` and debug generators with no syntactic `arguments` reference!).
    - Allocate `thisReg_` whenever the outer owns a `$this` slot (or use a valid temp when storing `$this`, and always load into `thisReg_` when allocated so parameter defaults like `function* g(a = this.x){}` work via `DirectFuncEmitter-expr.cpp:613-618`!).
  - `emitGeneratorOuterBody()`:
    1. Create `genEnv` (`rootEnvSize_ = finalGenEnvSize_`) reusing `DirectFuncEmitter.cpp:2125-2144` (including large-env `CreateEnvironment` fallback).
    2. Load `this` (`LoadParam 0` strict / `LoadThisNS` loose) into `thisReg_` and store into `genEnv[$this]`.
    3. If `$arguments` slot is allocated: initialize `argsReg_` to `undefined`, emit `ReifyArgumentsStrict` (`strictMode_ || !semInfo_->simpleParameterList`) or `ReifyArgumentsLoose`, store into `genEnv[$arguments]`.
    4. Emit formal parameters into `genEnv` + run `emitScopeDeclarations(semInfo_->getFunctionBodyScope())` synchronously before `CreateGenerator`.
    5. Store `$state = 0`, `$resumeIdx = 0`, emit `emitCreateGenerator(genReg, rootEnvReg_, innerFuncID)`, `emitRet(genReg)`.
  - `emitAsyncOuterBody()`:
    1. Create `genEnv` (`rootEnvSize_ = finalGenEnvSize_`).
    2. Non-arrow (`!isArrowLike_`) only: capture `$this` (via `thisReg_`) and (if allocated) `$arguments` (via `argsReg_`, same strict/loose rule); arrow (`async () =>`) skips step 2 completely and preserves full `incomingCapturedState`.
    3. Iterate formal params skipping Flow `this` (`DirectFuncEmitter.cpp:2326-2329`): for JS param `i = 0..K-1`, emit `LoadParam[Long](tmp, i + 1)` → `genEnv[$rawParam[i]]`; if `...rest` at zero-based index `K`, emit `emitBuiltinCallVals(tmp, BuiltinMethod::HermesBuiltin_copyRestArgs, {ExprVal::makeNumber(double(K))})` → `genEnv[$rawRest]`.
    4. Store `$state = 0`, `$resumeIdx = 0`, `emitCreateGenerator(genReg, rootEnvReg_, innerFuncID)`, `emitGetBuiltinClosure(spawnReg, BuiltinMethod::HermesBuiltin_spawnAsync)`, `emitCallSequenceVals(promReg, spawnReg, undefReg, {ExprVal::makeReg(genReg, false)})`, `emitRet(promReg)`.

- [ ] **Step 2.3: `GeneratorInner` fixed registers, centralized `useCapturedArguments`, & complete entry/exit state machine (`Spec §6`)**
  - Override root-depth increment in `assignFixedRegisters()` (`DirectFuncEmitter.cpp:2103-2108`) on every attempt for `GeneratorInner`: `curEnvDepth_ = D_gen`, `curEnvReg_ = rootEnvReg_`, `curDirectScopeID_ = layout.genScopeID`, seed `envStack_` with `ActiveEnvFrame{D_gen, rootEnvReg_, layout.genScopeID}`.
  - Reserve fixed regs: `rootEnvReg_`, `actionReg_`, `valueReg_`, and dedicated **`genScratchReg_`**.
  - Implement `bool useCapturedArguments(const sema::Decl *decl) const` and wire all 3 sites: `emitDeclLoad` (`DirectFuncEmitter.cpp:3486`), `genMemberExpr` (`DirectFuncEmitter-expr.cpp:1422`), and `genCallExpr` `.apply(..., arguments)` (`DirectFuncEmitter-expr.cpp:2618-2633`).
  - Update `genThisExpr` (`DirectFuncEmitter-expr.cpp:596`) and `emitLoadNewTarget` (`DirectFuncEmitter-expr.cpp:621-634`, caller `:880`) for `isGeneratorInner()`.
  - Emit complete `GeneratorInner` state machine matching Spec §6.2 verbatim:
    - Seed `genResumeLabels_[0] = L_case0` before body emission; initialize `genOuterTry_` (`cleanupDepth = 0`, `parentCleanup = nullptr`, `nearestCleanup = nullptr`, `genReturnTarget = &L_completeReturn`).
    - Entry block: `GetParentEnvironment(rootEnvReg_, 0)`, `LoadParam actionReg_, 1`, `LoadParam valueReg_, 2`, `$state` into `genScratchReg_`, `Executing (2)` → `L_throwExecuting` (no state mutation!), `Completed (3)` → `L_completed`, `SuspendedStart (0) && action != 0` → `L_suspendedStartAbrupt`, store `$state = 2`, if `layout.hasSuspensions` emit `JmpLong L_dispatch` else fall through to `L_case0`.
    - `[L_case0 .. L_bodyEnd)` inside `enterTry(genOuterTry_)` / `leaveTry(genOuterTry_)`: for async inner, init formal params from `$rawParam[]`/`$rawRest` + `emitScopeDeclarations(bodyScope)`; for sync inner, seed `curTdzState_ = layout.initialBodyTdz`; emit body (routing BOTH explicit `return` at `DirectFuncEmitter-stmt.cpp:233-243` AND concise arrow expression body at `DirectFuncEmitter.cpp:593-604` through `$handoffVal` + `Jmp *surroundingTry_->genReturnTarget`!); implicit fallthrough stores `undefined` → `$handoffVal` and jumps to `L_completeReturn`.
    - Cold exits after `L_bodyEnd`:
      - `L_uncaught` (`Catch genScratchReg_`, `$state = 3`, `Throw genScratchReg_`, followed by `finalizeTryHandlers(genOuterTry_)`),
      - `L_completeReturn` (`$state = 3`, allocate fresh temp `retValTmp`, load `$handoffVal` into `retValTmp`, **`emitMakeIterResult(genScratchReg_, retValTmp, true)`** with distinct dst != val, free `retValTmp`, `Ret genScratchReg_`),
      - `L_suspendedStartAbrupt` (`$state = 3`, `action == 1 ? Throw valueReg_ : (emitMakeIterResult(genScratchReg_, valueReg_, true); Ret genScratchReg_)`),
      - `L_completed` (`action == 1 ? Throw valueReg_ : action == 2 ? (emitMakeIterResult(genScratchReg_, valueReg_, true); Ret genScratchReg_) : (emitMakeIterResult(genScratchReg_, undefReg, true); Ret genScratchReg_)`),
      - `L_dispatch` (emitted iff `layout.hasSuspensions`, placed BEFORE `L_throwExecuting`: load `$resumeIdx` into `genScratchReg_`, emit `UIntSwitchImm` with `UIntSwitchRecord` carrying **absolute body offsets** `[L_case0..L_M]`, bounds `0..M`, default `L_throwExecuting`, per `DirectFuncEmitter.cpp:2723-2732` which computes relative displacements itself!),
      - `L_throwExecuting` (`ThrowTypeError`),
      - `L_transferDispatch` (emitted iff `!transferTargets_.empty()`: load `$handoffVal` into `genScratchReg_`, emit `UIntSwitchImm` with `UIntSwitchRecord` carrying **absolute body offsets** `[resolvedOffset_0..resolvedOffset_{T-1}]` in `transferTargetOrder_`, bounds `0..T-1`, default `L_throwExecuting`!).

- [ ] **Step 2.4: Complete `emitYieldPoint`, `liveTempRegs_`/`activeFixedRegs_`, & Task 2 prove-can-fail tests (`Spec §7`)**
  - Track `liveTempRegs_` in `allocTemp()`/`freeTemp()` (excluding failed-attempt reg 0 when `hitWideModeLimit_` triggers at `DirectFuncEmitter.cpp:2930-2948`) and `activeFixedRegs_` in capturing-loop entry/exit (tracking BOTH `envReg` and `outerEnvReg` for `ForBodyEnv` across body + copyback, plus `ForScopedEnv`'s `scopedFirstReg` & `scopedCarryRegs`).
  - Implement `ExprVal emitYieldPoint(uint32_t yieldValReg, bool yieldValOwnedTemp, bool isDelegated, YieldResumeMode mode, uint32_t dstReg = kNoReg)` (obtaining `dstIsTemp` locally via `chooseDst(dstReg, dstIsTemp)` for `Standard`, and returning `ExprVal::makeVoid()` for `RawAction`!) preserving EVERY step of Spec §7.1:
    1. Build `spillRegs = sort_unique(liveTempRegs_ ∪ activeFixedRegs_) \ (yieldValOwnedTemp ? {yieldValReg} : {})`; **update `maxSpillSlots_ = std::max<uint32_t>(maxSpillSlots_, spillRegs.size())`**.
    2. **Suspend sequence** (retaining `yield`/`await`'s own location, statement ID, and active scope):
       - For `i = 0 .. spillRegs.size() - 1`: `emitStoreToEnv(rootEnvReg_, layout.spillBaseSlot + i, spillRegs[i])`.
       - Allocate `uint32_t resumeIdx = genResumeLabels_.size()` (`>= 1`), append fresh `DirectLabel resumeLabel`.
       - Store `resumeIdx` → `genEnv[$resumeIdx]` and `1 (SuspendedYield)` → `genEnv[$state]` (using `genScratchReg_`).
       - If `isDelegated`: **`emitRet(yieldValReg)`** directly.
       - Else: **`emitMakeIterResult(genScratchReg_, yieldValReg, false)`** (distinct dst != val, zero leaked temps in `liveTempRegs_`!) and `emitRet(genScratchReg_)`.
    3. **Resume sequence** (`bindLabel(resumeLabel)`):
       - Free `yieldValReg` now if `yieldValOwnedTemp`.
       - Reload `spillRegs[i]` from `genEnv[layout.spillBaseSlot + i]`.
       - Restore coherent debugger scoping tuple + `hasRootEnvPublished_ = true` + `recordScopeTransitionDebugLoc()`.
       - **If `mode == YieldResumeMode::RawAction`:** bypass standard action dispatch and fall straight through to `genYieldStarExpr` with `actionReg_` and `valueReg_` live!
       - **If `mode == YieldResumeMode::Standard`:** `action == 1` → `emitThrow(valueReg_)` (inside active native HBC range); `action == 2` → store `valueReg_` → `$handoffVal` & `Jmp *surroundingTry_->genReturnTarget`; else copy `valueReg_` into fresh result register.
  - Wire non-delegated `YieldExpressionNode` in `DirectFuncEmitter-expr.cpp::genExpr`.
  - **Prove-can-fail tests (via `DirectGeneratorMode::ForceNative`):**
    - `HermesBCGenTests`: assert `GeneratorOuter`/`AsyncOuter`/`GeneratorInner` header fields (`FuncKind`, `ProhibitInvoke`, `ParamCount = 3`), exactly ONE generator root scope under inner/outer retries, sequential-yield `maxSpillSlots_` stays `O(1)`, exact 65,536-slot boundary succeeds while 65,537 fails with `"Error encoding bytecode"`, and inner wide-mode retry after an earlier `try { yield 1 } catch {}` succeeds!
    - `APITests`: execute basic `function*`, `yield`, `try { yield 1 } catch {}`, `async function`, `async () => 42` (runtime coverage; note `SemanticResolver.cpp:275-289` rewrites concise arrow bodies into a block with `ReturnStatement`, while the expression-body branch at `DirectFuncEmitter.cpp:586-604` is kept defensively routed through `$handoffVal`), two consecutive caught re-entries, `function* g(a = this.x){ yield a; }`, `function* g(){ eval("1"); yield 1; }`, and `arguments` access!
  - Build, prove tests fail when broken, pass green, commit Task 2.

---

## Task 3: Unified Single-Body Cleanup State Machine (`try/finally`, `for-of`, `ArrayPattern`, `switch`, Labeled `break`/`continue`, `return`)

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`

- [ ] **Step 3.1: Cleanup `SurroundingTry` wiring, packed `(labelIndex, isContinue)` transfer registry, & backward `AsyncBreakCheck` trampolines (`Spec §8.1–8.2`)**
  - In `enterTry`: for cleanup-bearing entry `T` (`T.finBodyLabel != nullptr`), set `T.parentCleanup = T.outer ? T.outer->nearestCleanup : nullptr`, `T.nearestCleanup = &T`, `T.cleanupDepth = T.parentCleanup ? T.parentCleanup->cleanupDepth + 1 : 1`, `T.genReturnTarget = T.genReturnLabel`, and capture full `T.savedEntryState` (`{curLexScope_, curDirectScopeID_, curEnvReg_, curEnvDepth_, envStack_.size()}`). (Catch-only inheritance is already active from Task 1!)
  - Transfer registry keyed by `packTransferKey(labelIndex, isContinue)`:
    - Same-loop `continue` vs `break` rule: closing loops (`for-of`, `for-await-of`) at depth `d` store `continueCleanupDepth = d` and `breakCleanupDepth = d - 1` on `GotoLabel`; non-closing loops, labeled statements, and `SwitchStatement` (break only) store `enclosingCleanupDepthAt(node)`.
    - When `emitAsyncBreakCheck_` is enabled on a loop, emit a destination-side `continueTrampolineLabel` (with loop env & exception scope active) that emits **`emitAsyncBreakCheck()` ONCE** followed by an unchecked jump (NOT `emitJmpTo`'s backward-check path!) to `continueTarget`; **resolve registered `(labelIndex, true)` transfers to `continueTrampolineLabel`'s offset** (never the raw loop offset!) so routed continues execute exactly one `AsyncBreakCheck`!
    - For already-bound backward destinations (loops when `!emitAsyncBreakCheck_`, or already-emitted `continueTrampolineLabel`), capture `resolvedOffset` immediately when registering; for forward destinations (`break`, `SwitchStatement` `:1011, 1078`, forward `continueTrampolineLabel`), publish `resolvedOffset` when the label binds before `ScopedLabel` destruction!

- [ ] **Step 3.2: `beginCleanupBody` / `emitCleanupExitDispatch`, literal Spec §8.3 predecessors, & native `IteratorClose` polarity (`Spec §8.3, §9.1`)**
  - Helper `mergeFinEntryTdz(SurroundingTry &T)`: if `!T.hasFinEntryTdz`, copy `curTdzState_` directly into `T.finEntryTdz` and set `T.hasFinEntryTdz = true` (avoiding needless `MaybeInit` degradation on the first predecessor!); otherwise merge via `joinTdzState` + `degradeUninitToMaybeInit`.
  - Implement **`beginCleanupBody(SurroundingTry &T)`** (restores `{curLexScope_, curDirectScopeID_, curEnvReg_, curEnvDepth_, envStack_}` from `T.savedEntryState`, sets `curTdzState_ = T.finEntryTdz`, calls `recordScopeTransitionDebugLoc()`) and **`emitCleanupExitDispatch(SurroundingTry &T, DirectLabel &afterTry)`** matching Spec §8.3 step 4 verbatim:
    - `finKind_T == 0 (Normal)` → `Jmp afterTry`.
    - `finKind_T == 1 (Throw)` → load `finVal_T` & `emitThrow`.
    - `finKind_T == 2 (Return)` → load `finVal_T` into `genScratchReg_`, store `genScratchReg_` → `$handoffVal`, `Jmp *T.outer->genReturnTarget`.
    - `finKind_T >= 3 (Jump(transferID))`:
      - **If `T.parentCleanup != nullptr`:** compare `finVal_T` (`targetCleanupDepth`) `< T.parentCleanup->cleanupDepth`; if true, copy **`finKind_T` → `finKind_parent` AND `finVal_T` → `finVal_parent`** and `Jmp T.parentCleanup->finBodyLabel`.
      - Otherwise (terminal jump): **store `tid = finKind_T - 3` into `genEnv[$handoffVal]`** and `Jmp L_transferDispatch` (guarded / defensive trap if `transferTargets_` is empty so no `JmpLong(0)` is ever unbound!).
  - Wire ALL predecessors explicitly into `T.finBodyLabel` (each calling `mergeFinEntryTdz(T)`):
    - Normal fallthrough (`try/finally`): store `0` → `finKind_T`, `Jmp T.finBodyLabel`.
    - Normal completion of **`ArrayPattern`** (replacing the separate normal close at `DirectFuncEmitter-expr.cpp:4254-4272` inside `GeneratorInner`): if `iterReg === undefined` (`JmpUndefined afterTry`), bypass cleanup completely; else store `0` → `finKind_T` and `Jmp T.finBodyLabel` (so a partially consumed custom iterator calls `.return()` once on normal completion!).
    - `T.catchLabel`: `Catch ex`, store `1` → `finKind_T`, **`ex` → `finVal_T`**, `Jmp T.finBodyLabel`.
    - `T.genReturnLabel`: load `$handoffVal` into `genScratchReg_` immediately, store `2` → `finKind_T`, **`genScratchReg_` → `finVal_T`**, `Jmp T.finBodyLabel`.
    - Crossing `break`/`continue`: store `3 + tid` → `finKind`, `targetCleanupDepth` → `finVal`, `Jmp innermostCleanup->finBodyLabel`.
    - Emit `try/finally` finalizer **once** outside `T`'s protected range and inside `T.outer`'s range!
  - Wire sync `for-of` (`DirectFuncEmitter-stmt.cpp`) and `ArrayPattern` (`DirectFuncEmitter-expr.cpp`) inside `GeneratorInner` using native `IteratorBegin`/`IteratorNext`/`IteratorClose`:
    - Keep `IteratorBegin` and `IteratorNext` unprotected (suspending `ArrayPattern`'s own range around each step, `DirectFuncEmitter-expr.cpp:4140-4168`), bypass close on loop exhaustion, guard ALL `ArrayPattern` close paths with `JmpUndefined L_skipClose, iterReg` (`DirectFuncEmitter.cpp:5001-5008`), and emit separate `emitIteratorClose(iterReg, /* ignoreInner */ 1)` ONLY for `finKind_T == 1 (Throw)` vs `emitIteratorClose(iterReg, /* ignoreInner */ 0)` otherwise!
  - **Prove-can-fail tests (via `ForceNative` in `APITests`):** `try/finally` + intervening `try/catch` + `try/finally` labeled break, `try{return 1}finally{L:try{yield 0}finally{break L}}`, `switch` break across `try/finally`, `for-of` `continue`/`break`/`return`/`throw` + throwing `next()` + competing close errors, short, exhausted, and **partially consumed custom-iterator `ArrayPattern`** (verifying `.return()` is invoked exactly once on normal completion!).
  - Build, prove tests fail when broken, pass green, commit Task 3.

---

## Task 4: `yield*`, `await`, & `for-await-of`

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`

- [ ] **Step 4.1: Implement `yield* expr` (`genYieldStarExpr`, `Spec §9.2`) & AST dispatch**
  - Wire `YieldExpressionNode` with `_delegate == true` → `genYieldStarExpr` and `AwaitExpressionNode` → `genAwaitExpr` in `DirectFuncEmitter-expr.cpp::genExpr` (`:431-438, 551-556`).
  - Acquire `{iterator, nextMethod}` via intrinsic `emitGetBuiltinClosure(symReg, BuiltinMethod::globalThis_Symbol)` + **`emitPropGetById(symIterReg, symReg, modCtx_.getOrAddIdentifierID("iterator"), /* tryGet */ false)`** (`DirectFuncEmitter.h:2267`, `DirectFuncEmitter.cpp:3701-3721`) + `HermesBuiltin_getMethod(exprReg, symIterReg)` + call + `emitEnsureObject` + `iterator.next`; initialize `receivedReg = undefined`, allocate `resultReg`.
  - Implement `emitIteratorCloseSlow(iterReg, ignoreInnerException)`: `HermesBuiltin_getMethod(iterReg, "return")`; if `undefined`, return immediately; else invoke `returnMethod.call(iterReg)` (0 args) + `emitEnsureObject` (when `!ignoreInnerException`).
  - Emit single shared `L_doDelegatedYield` (`YieldResumeMode::RawAction`) matching Spec §9.2 verbatim:
    - `L_callNext`: `innerResult = nextMethod.call(iterator, receivedReg)` (1 arg), `emitEnsureObject(innerResult, "iterator.next() did not return an object")`, if `innerResult.done` → `resultReg = innerResult; Jmp L_exit`, else → `Jmp L_doDelegatedYield`.
    - `L_doDelegatedYield`: `emitYieldPoint(innerResult, /* yieldValOwnedTemp */ false, /* isDelegated */ true, YieldResumeMode::RawAction)` (returns `ExprVal::makeVoid()`) → resume dispatch:
      - `Action::Next (0)`: `receivedReg = valueReg_; Jmp L_callNext`.
      - `Action::Throw (1)`: `throwMethod = HermesBuiltin_getMethod(iterator, "throw")`; if `undefined` → `emitIteratorCloseSlow(iterator, false)` + `ThrowTypeError("yield* delegate must have a .throw() method")`; else `innerResult = throwMethod.call(iterator, valueReg_)` + `emitEnsureObject` + if `innerResult.done` → `resultReg = innerResult; Jmp L_exit`, else → `Jmp L_doDelegatedYield`.
      - `Action::Return (2)`: `returnMethod = HermesBuiltin_getMethod(iterator, "return")`; if `undefined` → **store `valueReg_` → `genEnv[$handoffVal]`** + `Jmp *surroundingTry_->genReturnTarget`; else `innerResult = returnMethod.call(iterator, valueReg_)` + `emitEnsureObject` + if `innerResult.done` → **store `innerResult.value` → `genEnv[$handoffVal]`** + `Jmp *surroundingTry_->genReturnTarget`, else → `Jmp L_doDelegatedYield`.
    - `L_exit`: read `resultReg.value` into output dst, free temps!

- [ ] **Step 4.2: Implement `await` (`emitAwaitInternal`) & `for-await-of` (`genAsyncForOfStatement`, `Spec §9.3`)**
  - In `DirectFuncEmitter-stmt.cpp::genForOfStatement`: branch `if (loop->_await) { genAsyncForOfStatement(loop); return; }` and remove `assert(!loop->_await)` (`:802-804`).
  - `emitAwaitInternal(valReg, needsOverloadYield, dstReg = kNoReg)`: when `needsOverloadYield` (`!isFromAsyncFunction()`), wrap via `emitGetBuiltinClosure(fn, BuiltinMethod::HermesBuiltin_awaitAsyncGenerator)` + `emitCallSequenceVals`; then return `emitYieldPoint(valReg, /* yieldValOwnedTemp */ owned, /* isDelegated */ false, YieldResumeMode::Standard, dstReg)`.
  - `genAsyncForOfStatement`:
    1. Head scope before `rhs` (matching `DirectFuncEmitter-stmt.cpp:815-823` independently!): if `envInfo != nullptr`, create & push head `ForInOfEnv`; **unconditionally whenever `loopScope != nullptr`, run `emitScopeDeclarations(loopScope)`** (so uncaptured TDZ loops like `let x = [1]; for await (let x of x) {}` work even with no `ForInOfEnv`!); evaluate `rhs`; if `envInfo != nullptr`, pop head env.
    2. Obtain async iterator via `emitGetBuiltinClosure(fn, BuiltinMethod::HermesBuiltin_makeAsyncIterator)` + `emitCallSequenceVals`; cache `nextMethodReg = iterReg.next`.
    3. `getNextLabel`: call `rawNext = nextMethodReg.call(iterReg)` (0 args), await via `emitAwaitInternal(rawNext, !isFromAsyncFunction())`, **then** validate `emitEnsureObject(nextResult, "iterator.next() did not return an object")` (post-await per ES2023 §14.7.5.6 step 5.e).
    4. If `nextResult.done` truthy → `Jmp exitLabel`.
    5. **Read `nextVal = nextResult.value` BEFORE `enterTry(forAwaitTry)`** (`ESTreeIRGen-stmt.cpp:1042-1044`).
    6. Enter `forAwaitTry` with canonical enclosing env → if `envInfo != nullptr`, create sibling per-iteration `ForInOfEnv` and push active env → **unconditionally whenever `loopScope != nullptr`, run `emitScopeDeclarations(loopScope)`** (matching `DirectFuncEmitter-stmt.cpp:870-880`!) → assign `lhs = nextVal` → emit body → if `envInfo != nullptr`, pop per-iteration env → `leaveTry(forAwaitTry)` → `Jmp getNextLabel`.
    7. In `forAwaitTry`'s cleanup body: implement `emitAsyncIteratorCloseSlow(iterReg, ignoreInnerException, !isFromAsyncFunction())` handling `returnMethod === undefined` immediate exit (no extra await!), throw error suppression inside inner `try/catch` preserving `finVal_T` across `await`, and non-throw awaited `emitEnsureObject`.
  - **Prove-can-fail tests (via `ForceNative` in `APITests`):** `yield*` (`globalThis.Symbol = undefined`, `.throw()`, `.return()`), `await`, `for await` (throwing `.value` getter, absent `.return`, post-await `EnsureObject`, non-lexical LHS, uncaptured head TDZ & per-iteration TDZ), and `async function*` (with `.withEnableAsyncGenerators(true)`).
  - Build, prove tests fail when broken, pass green, commit Task 4.

---

## Task 5: Debugger (`-Xg3`), `ScopedSyntheticGenCode`, Local `eval()`, Enabling Default Native Routing, & Preserving All IR-Bridge Coverage

**Files:**
- Modify: `include/hermes/Sema/SemContext.h`
- Modify: `lib/Sema/SemContext.cpp`
- Modify: `lib/Sema/SemanticResolver.cpp`
- Modify: `include/hermes/BCGen/HBC/DirectBCGen.h`
- Modify: `lib/BCGen/HBC/HBC.cpp`
- Modify: `lib/BCGen/HBC/BCProviderFromSrc.cpp`
- Modify: `lib/CompilerDriver/CompilerDriver.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`
- Modify: `unittests/AST/ResolverTest.cpp`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`
- Modify: `test/BCGen/HBC/Direct/ir-fallback-bridge.js`
- Modify: `test/BCGen/HBC/Direct/classes-lazy-and-fallback.js`
- Modify: `test/BCGen/HBC/Direct/lazy-direct.js`
- Create: `test/BCGen/HBC/Direct/force-fallback-generators-flag.js`

- [ ] **Step 5.1: `ScopedSyntheticGenCode`, `bindLabel`/`recordDebugLoc` suppression, & exact instruction-level debugger scoping (`Spec §10.1–10.2`)**
  - Add RAII `ScopedSyntheticGenCode` setting `inSyntheticGenCode_ = true`, `curLoc_ = SMLoc{}`, `hasRootEnvPublished_ = false` around: entry dispatch, **resume-reload** sequences (NOT suspend sequences, which keep the `yield`/`await`'s location, `statementCount_`, and active scope so cached-constant `yield 1`/`await 0` breakpoints fire before suspension!), and post-body cold blocks.
  - Explicitly update `bindLabel` (`DirectFuncEmitter.cpp:3904-3906`) to pass `forceValid = !inSyntheticGenCode_` and `recordDebugLoc` (`:4090-4093`) to skip substituting `getFuncSourceRange().Start` while `inSyntheticGenCode_` is true (emitting `line=0` gaps with `llvh::None` scoping). Ensure root scope is published again at initial `L_case0` AND immediately after each resume reload!
  - Add a scoped helper `ScopedSyntheticExplicitDebug(explicitLoc, rootScope, /* statement */ 0)` that temporarily disables `inSyntheticGenCode_`, sets `curLoc_ = getFuncSourceRange().Start`, `curEnvReg_ = rootEnvReg_`, `curLexScope_ = semInfo_->getFunctionBodyScope()`, `curDirectScopeID_ = layout.genScopeID`, `hasRootEnvPublished_ = true`, and `statementCount_ = 0` **at the exact instruction emission** of:
    1. `L_dispatch`'s `emitAsyncBreakCheck()` (and `L_case0`'s entry check when `!layout.hasSuspensions`),
    2. `L_uncaught`'s `emitThrow`, `L_completed`'s `emitThrow`, `L_suspendedStartAbrupt`'s `emitThrow`, and `L_throwExecuting`'s `ThrowTypeError` (`CallBuiltin` at `DirectFuncEmitter.cpp:4551-4561`)!
  - Persist `thisSlot`, `newTargetSlot`, and `argumentsSlot` on `DirectFunctionMeta::capturedState` (`DirectFuncEmitter.cpp:542-566`) for **every `GeneratorInner`**.
  - Under `debugMode_`: non-arrow `GeneratorOuter`/`AsyncOuter` always allocate and populate own `$this`/`$arguments`; arrow `AsyncOuter` (`async () =>`) NEVER allocates its own `$this`/`$arguments` and preserves `incomingCapturedState`; any non-arrow function (including constructors and non-arrow `GeneratorOuter`/`AsyncOuter`) with `semInfo_->containsArrowFunctions` allocates and populates `argumentsSlot` (`DirectFuncEmitter.cpp:1500-1508, 1523-1531, 1941-1949`) and forwards it through intervening arrows.

- [ ] **Step 5.2: Flip default routing & remove obsolete `hasDirectBCUnsupported`**
  - Remove `hasDirectBCUnsupported` from `SemContext.h:387-390`, `SemContext.cpp:38`, `SemanticResolver.cpp:1810-1812` (keeping `!astContext_.isGeneratorEnabled()` diagnostics!), `HBC.cpp:510`, `BCProviderFromSrc.cpp:252`, `CompilerDriver.cpp:2145`, `DirectBCGen.cpp:1138`, and obsolete comments in `DirectBCGen.h:92-94`; update `unittests/AST/ResolverTest.cpp:556-599`.
  - In `isDirectBCFunctionSupported` (`DirectBCGen.cpp:1050-1193`): default mode (`DirectGeneratorMode::Default`) now returns `true` for generators, async functions, `YieldExpression`, `AwaitExpression`, and `ForOfStatement._await` (while `DirectGeneratorMode::ForceFallback` returns `false` for `isGenerator || isAsync`).

- [ ] **Step 5.3: Update debugger expectations, preserve 100% of existing IR-bridge & rollback test coverage, & prove CLI flag**
  - **Update synchronous arrow debugger expectation (`DirectDebuggerTest.EvalInFrameArgumentsInRegularAndArrow`, `DebuggerTest.cpp:1576-1622`):** Spec §10.1 now captures enclosing `arguments` under `debugMode_` for `arrowHostNoArgs(7)` even without syntactic references, so update its arrow-inside-non-arrow expectations from `undefined, 0, undefined` to `7, 1, 7` (preserving the regular-function and explicitly captured cases; no fallback mode needed because this test uses only synchronous functions and arrows!).
  - **Wrap existing IR-bridge & rollback tests with scoped `DirectGeneratorMode::ForceFallback` (asserting `fallbackReservations > 0`) AND add native counterparts:**
    - `DirectInfraTest.cpp:1464` (`FallbackBatchRollbackAndFuncIDReuse`) + `DebuggerTest.cpp:1855` (`SmartCompilationFallbackRollbackAndReuse`): keep the existing `ForceFallback` + `setFailOnFallbackRootIndexForTest(1)` rollback tests, AND add native rollback twins that trigger a deterministic Direct compile error via an `Uninit` TDZ error (`y; let y = 1;`, without `-test262`, `DirectFuncEmitter.cpp:2910-2914`) in `C2`, asserting `innerFuncID`, `FunctionSourceTable`, and `DebugInfo` all roll back cleanly (plus positive native controls asserting `fallbackReservations == 0`)!
    - ALL 4 IR-bridge tests in `DebuggerTest.cpp`:
      1. `IRFallbackAsyncGeneratorInspectionAndEvalUnderDirectAncestors` (`:1951`)
      2. `StandaloneEvalRootIRFallbackWithLazyMethod` (`:2160` — force fallback across entire test including lazy invocation; native twin asserting `evalProvider->getModule() == nullptr` and `fallbackReservations == 0`)
      3. `DirectRootEvalWithNestedIRFallbackStandaloneTeardown` (`:2376`)
      4. `DirectClassBaseAndDerivedConstructorEvalInFrame` (`:2717`) & `DirectClassPrivateEvalDirectAndIRFallback` (`:2981`)
  - Update `test/BCGen/HBC/Direct/{ir-fallback-bridge.js,classes-lazy-and-fallback.js,lazy-direct.js}` to pass `-Xdirect-force-fallback-generators` on the IR-bridge RUN lines plus native `-Od` RUN lines; create `test/BCGen/HBC/Direct/force-fallback-generators-flag.js` running paired eager AND `-lazy` CLI runs on `function* g(a = 1) { try { yield arguments.callee === g ? "loose" : "other"; } catch (e) { yield e.name; } }` — checking distinct `"loose"` under `-Od -Xdirect-force-fallback-generators` (IR fallback per `ESTreeIRGen-func.cpp:838-842`) vs `"TypeError"` under native `-Od` (Spec §5.1/§12.1) on BOTH eager and `-lazy` runs (plus eager `-dump-bytecode` verification), proving the actual CLI flag triggers fallback under both eager and lazy compilation and fails if the driver setter is removed!
  - Build & run ALL CMake test binaries (`HermesBCGenTests`, `HermesASTTests`, `APITests`, `APILeanTests`), `ninja -C /tmp/sh-gen-asan -j16 check-hermes`, AND `/tmp/sh-gen-off` (`HERMES_ENABLE_DIRECT_BCGEN=OFF`) `check-hermes`! Commit Task 5.

---

## Task 6: Comprehensive Test Matrix, `test262`/`mjsunit`, Arm64, & Pinned Release Callgrind / `.text` Gate

**Files:**
- Modify: `unittests/BCGen/DirectInfraTest.cpp`
- Modify: `unittests/API/DebuggerTest.cpp`
- Create: `test/BCGen/HBC/Direct/generators.js`
- Create: `test/BCGen/HBC/Direct/generators-tdz-test262.js`
- Create: `test/BCGen/HBC/Direct/generators-errors.js`
- Create: `test/BCGen/HBC/Direct/generators-async-break.js`
- Create: `test/BCGen/HBC/Direct/async-functions.js`
- Create: `test/BCGen/HBC/Direct/generator-debugger.js` + `test/BCGen/HBC/Direct/generator-debugger.js.debug`
- Create: `test/BCGen/HBC/Direct/step-in-async-direct.js` + `test/BCGen/HBC/Direct/step-in-async-direct.js.debug`
- Create: `test/jit/direct-generators.js`
- Audit: `utils/testsuite/skiplist.json`

- [ ] **Step 6.1: Author all remaining Spec §11 tests & verify prove-can-fail**
  - `DirectInfraTest.cpp` (`HermesBCGenTests`):
    - Eager + lazy zero-fallback compile proof (`CompileFlags::directBCGen = true`, `enableAsyncGenerators = true`, `flags.lazy = true`, `preemptiveFileCompilationThreshold = 0`, `preemptiveFunctionCompilationThreshold = 0`): assert `bm.isDirectMode()`, lazy stubs exist before and are replaced after `compileLazyFunction`, `DirectBatchStats::fallbackReservations == 0` (active in Release too!), `#ifndef NDEBUG` `setFailOnFallbackRootIndexForTest(0)`.
    - Outer-only wide-mode retry test (260 independently materialized `h()` call args in outer default, narrow inner yielding `{a: 1}`): assert `outerWideRetries == 1 && innerWideRetries == 0` and clean inner literal decoding.
    - Exact 65,536-slot success + 65,537-slot overflow (`"Error encoding bytecode"`) tests.
  - `DebuggerTest.cpp` (`APITests`, VM-linked!):
    - Eager + lazy execution zero-fallback proof: execute an inspected Direct `BCProviderFromSrc` (asserting `bm.isDirectMode()`!) AND runtime execution with `.withDirectBCGen(true)`, `.withEnableAsyncGenerators(true)`, `CompilationMode::ForceLazyCompilation` (`API/hermes/hermes.cpp:327-339`), keeping `#ifndef NDEBUG` `setFailOnFallbackRootIndexForTest(0)` active through lazy execution AND asserting `fallbackReservations == 0` (active in Release too!) after draining Promises/microtasks!
    - `triggerAsyncPause` test: create `it = g(42)` (`function* g(a){yield 0;yield a}`), execute the first `it.next()`, call **`triggerAsyncPause(AsyncPauseKind::Explicit)`** (`API/hermes/DebuggerAPI.h:207`, `DebuggerTest.cpp:1510`), invoke the saved native `GeneratorPrototype.next` via `callWithThis(*rt, it)` (receiver is the `JSGeneratorObject` `it`, NOT `g`!), and verify paused inner function, exact `AsyncBreakCheck` instruction (via the VM callback pattern at `DebuggerTest.cpp:2212-2222`), `statement == 0`, valid root scope, and `a === 42`.
    - `pauseOnThrow uncaught` + `step` on `function* g(){ yield 1; throw 2; }` (verifying valid source location & root scope, no `Debugger.cpp:367-369` assert).
    - Multi-line header-line breakpoint (`function* g(a) {\n  yield a;\n}` & parameterless `async function`) resolving specifically to `outer`'s prologue; single-line line-only (`outer`) vs body-column (`L_case0`) breakpoints; stepping into initial & subsequent `.next()`; cached-constant `yield 1`/`await 0` breakpoint firing before suspension; post-await debugger frame `eval` draining microtasks (`g.call({x:7}, 42)` and `async () =>`).
  - Split lit files cleanly (avoiding incompatible flags in one file!):
    - `test/BCGen/HBC/Direct/generators.js` with exact RUN lines (all ES6-block-scoped runs share `--check-prefix=CHECK`, while default ES5-scoping runs use `--check-prefix=CHECK-ES5` for `for (let i = 0; i < (yield); i++) fns.push(() => i)` per `basic-fastpath.js:9-10`!):
      - `%hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`
      - `%hermes -Od -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`
      - `%hermes -Od -eager %s | %FileCheck --check-prefix=CHECK-ES5 %s`
      - `%hermes -Od -lazy %s | %FileCheck --check-prefix=CHECK-ES5 %s`
      - `%hermes -Od -Xg3 -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`
      - `%hermes -Od -emit-async-break-check -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`
      - `%hermesc -Od -Xes6-block-scoping -Xenable-tdz -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck %s` (matching `od-flag.js:26`, since `lit.cfg` has no `%hvm` substitution)
      - `%hermes -Od -Xes6-block-scoping -Xenable-tdz -dump-bytecode %s | %FileCheck --check-prefix=CHECK-BC %s` (without `-lazy`, asserting fast `IteratorBegin`/`IteratorNext`/`IteratorClose` and NO redundant `ThrowIfEmpty` on `function* g(a = 1){ yield a; }`!)
      Covering all positive Spec §11.2 cases, all 4 wide-mode categories, `switch` break across `try/finally`, `globalThis.Symbol = undefined; yield* [1]`, and lazy `({*m(){'show source'; yield 1}}).m.toString()`.
    - `test/BCGen/HBC/Direct/generators-tdz-test262.js` (`%hermes -Od -Xes6-block-scoping -Xenable-tdz -test262 %s`): runtime `ReferenceError` TDZ cases (`function* g(){yield x;let x=1}`, `let x=[1]; for await (let x of x){}`).
    - `test/BCGen/HBC/Direct/generators-errors.js` (`(! %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s > %t.err 2>&1) && %FileCheck %s < %t.err`, matching `od-flag.js:30-34` so `pipefail` never masks a failed `FileCheck`!): negative default-TDZ compile-error tests checking both TDZ diagnostics for `function* g(){yield x;let x=1}` and `let x = [1]; for await (let x of x) {}`!
    - `test/BCGen/HBC/Direct/generators-async-break.js`: bytecode-only `-Od -emit-async-break-check -dump-bytecode` verifying `UIntSwitchImm` destination points to the continue trampoline and emits exactly ONE `AsyncBreakCheck` on `function* g(){while(true){try{continue}finally{}}}`!
    - `test/BCGen/HBC/Direct/async-functions.js` (with `-Xasync-generators` for `async function*` eager/lazy/residual parity tests): all positive Spec §11.4 cases.
    - `test/BCGen/HBC/Direct/generator-debugger.js` + `.debug` AND `test/BCGen/HBC/Direct/step-in-async-direct.js` + `.debug` (`// REQUIRES: debugger, direct_bcgen`, running `%hdb -Od` — NO `-Xg3` flag!).
    - `test/jit/direct-generators.js` (`// REQUIRES: jit, direct_bcgen`, `-Od -Xjit=force -Xdump-jitcode=2` WITHOUT `-Xg3`, matching successful JIT compilation by inner function ID on x86_64 and arm64!).

- [ ] **Step 6.2: Run complete validation & pinned Release Callgrind / `.text` gate**
  - ASan+Debug+Debugger+JIT (`/tmp/sh-gen-asan`): `HermesBCGenTests`, `HermesASTTests`, `APITests`, `APILeanTests`, `ninja -C /tmp/sh-gen-asan -j16 check-hermes`, PLUS standalone `/tmp/sh-gen-asan/bin/hermesc -Od -Xes6-block-scoping -Xenable-tdz -emit-binary -out /tmp/gen.hbc xplat/static_h/test/BCGen/HBC/Direct/generators.js && /tmp/sh-gen-asan/bin/hvm /tmp/gen.hbc > /tmp/gen.out && /tmp/sh-gen-asan/bin/FileCheck xplat/static_h/test/BCGen/HBC/Direct/generators.js < /tmp/gen.out` check (preserving `hvm`'s exit status without pipe masking)!
  - Direct-OFF (`/tmp/sh-gen-off`): `ninja -C /tmp/sh-gen-off -j16 check-hermes`.
  - Buck2:
    - `buck2 test fbsource//xplat/static_h:HermesUnitTests`
    - `buck2 run fbsource//xplat/static_h:lit`
    - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:lit`
    - `buck2 test fbsource//xplat/static_h:testsuite_tests_direct fbsource//xplat/static_h:testsuite_tests_direct_lazy` (audit `utils/testsuite/skiplist.json`).
  - Pinned Release Callgrind & `.text` comparison (`/tmp/sh-gen-release-on` & `/tmp/sh-gen-release-off` at `HEAD` vs pre-Task-1 commit `2861a404f1b6`):
    - Non-generator Octane compile & execution Callgrind CPU instructions + `hermes` `.text` size (both ON and OFF builds, using `-O` on OFF).
    - Suspending and non-suspending `for-of` / `ArrayPattern` array iteration inside `async` / generator functions vs pre-Task-1 IR fallback (and `-Xdirect-force-fallback-generators`).
  - Run `arc lint` clean, commit Task 6.
