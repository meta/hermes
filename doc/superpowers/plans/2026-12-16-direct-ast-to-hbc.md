# Direct AST-to-HBC Baseline Compiler Implementation Plan (Phase 0 + Phase 1)

> **For agentic workers:** Implement this plan task-by-task in strict order. Every
> task compiles cleanly and passes its targeted tests before moving to the next.
> Every new test is proven able to fail by breaking the behavior under test,
> verifying the failure, restoring, and re-running green.

**Goal:** Build the single-pass **Direct AST-to-HBC** baseline compiler
(`lib/BCGen/HBC/DirectBCGen/`) behind `-Xdirect-hbc` and
`CompileFlags::directBCGen`, supporting untyped ES5 + core ES6, prepended
`constPrologue_` caching, wide-mode (`> 256` regs) spilling, all four
`DebugInfoSetting` levels (`NONE`, `THROWING`, `SOURCE_MAP`, `ALL`, including
lazy compilation, variable inspection, and debugger `evalInFrame`), and
transactional per-function IR fallback with a captured-scope bridge (for
generators, `async`, and Phase-1 ES6 classes).

**Spec:** `doc/superpowers/specs/2026-12-16-direct-ast-to-hbc-design.md`
(pinned at commit `0401ab31eb7680c423dce6c1c7315f61f590abbf`, all 26 Codex
findings closed).

Read the spec and `DESIGN-PRINCIPLES.md` in full before starting any task.

## Global Constraints

- **Repo & SCM:** Sapling (`sl`) repository at
  `/data/atlas/boxes/full-fbsource/xplat/static_h`. NEVER run `git` or `cd`
  persistently. Commit each task with `sl commit` (pre-commit hook runs `arc f`);
  fold review fixes into the commit they fix (`sl amend`).
- **Build trees (strictly outside EdenFS checkout):**
  - Primary ASan+Debug+Debugger+MemoryInstrumentation tree:
    `/tmp/sh-build-asan` (`-DCMAKE_BUILD_TYPE=Debug
    -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS="-O1"
    -DCMAKE_C_FLAGS="-O1" -DHERMES_ENABLE_DEBUGGER=ON
    -DHERMES_MEMORY_INSTRUMENTATION=ON
    -DCMAKE_C_COMPILER=/usr/local/bin/clang.par
    -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par
    -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`)
  - Release benchmark tree:
    `/tmp/sh-build-release` (`-DCMAKE_BUILD_TYPE=Release
    -DHERMES_ENABLE_DEBUGGER=ON` with same compilers and tinfo/readline flags)
  - JIT verification tree (Task 9):
    `/tmp/sh-build-jit` (`-DCMAKE_BUILD_TYPE=Release -DHERMESVM_ALLOW_JIT=2`
    with same compilers and tinfo/readline flags)
  - Always build with `-- -j12` (32 GiB container limit) and run `hermes-lit`
    with `LIT_OPTS="-j16"` (`core_memory.md`), never running two heavy builds
    or test jobs concurrently.
- **Lean VM parity:** `hermesHBCBackendLean` (`lib/BCGen/HBC/CMakeLists.txt`)
  compiles `DebugInfo.cpp`, `BCProvider.cpp`, `HBCStub.cpp` linking ONLY
  `hermesSupport`. Never add non-`hermesSupport` includes to `DebugInfo.h`, and
  keep `HBCStub.cpp` in sync with every signature change in `HBC.h`. Verify
  `APILeanTests` builds alongside `APITests`.
- **GC safety:** Every edit in `lib/VM/`, `include/hermes/VM/`, or `API/hermes/`
  follows `gc-safe-coding` (`Locals`/`PinnedValue`, no raw pointers across
  safepoints).
- **Code style:** C++17, no exceptions/RTTI, 80 columns, 2-space indent, MIT
  license header on every new file, doc comments on every declaration.
- **Scope boundary (Phase 0 + Phase 1):** Untyped JS only (`-typed` stays on
  IR); zero HBC format/opcode changes; ES6 classes, generators, and `async`
  route through IR fallback (whole-program fallback if at root `ProgramNode`,
  per-function fallback otherwise); Phase 2 native classes and `.call`/`.apply`
  fast path and Phase 3 default enablement remain future commits.
- **Spec resolution on `CompilationData::globalSourceRange` (P8):**
  `BCProviderFromSrc::createBCProviderFromSrc` only retains compilation data
  (`M` / `astContext` / `globalSourceRange`) when `compileFlags.lazy ||
  compileFlags.debug` (`BCProviderFromSrc.cpp:256`). At that boundary
  (`BCProviderFromSrc.cpp:170`), copy the input `Buffer` bytes into an owned
  `llvh::MemoryBuffer` (`MemoryBuffer::getMemBufferCopy(...)`,
  `MemoryBuffer.h:38`) whenever `lazy || debug` so retained `SMRange`s own
  their bytes regardless of whether the caller passed a borrowed `Buffer`
  wrapper! Eager non-debug compilations never run debugger breakpoint
  coordinate lookup and leave `astContext` and `globalSourceRange` empty.

## Verified Baseline Facts (commit `0401ab31eb76`)

- `/tmp/sh-build-asan` (`hermes`, `hermesc`) and `/tmp/sh-build-release`
  (`hermes`, `hermesc`) both configure and build cleanly with Clang 21.1.0.
- Existing unit-test targets used by this plan:
  - `HermesASTTests` (`unittests/AST/CMakeLists.txt`, links `hermesParser` +
    `hermesSema`, contains `ResolverTest.cpp`).
  - `HermesBCGenTests` (`unittests/BCGen/CMakeLists.txt`, `BCSources` list,
    links `hermesHBCBackend` + `hermesBackend`).
  - `APITests` (`unittests/API/CMakeLists.txt`, contains `DebuggerTest.cpp`)
    and `APILeanTests`.
- Key verified source anchor lines:
  - `include/hermes/Sema/SemContext.h:192-210` (`Decl`), `:230-285`
    (`LexicalScope`), `:291-427` (`FunctionInfo`), `:639-692` (`SemContext`
    members; `directScopeTable_` goes LAST after `promotedFunctionDecls_` so
    `~DirectScopeTable()` runs before `decls_`/`scopes_`/`functions_`/`parent_`).
  - `include/hermes/Utils/Options.h:43` (`BytecodeGenerationOptions`).
  - `include/hermes/IR/IR.h:2274-2285` (`Module::templateObjectIDMap_`).
  - `include/hermes/BCGen/HBC/DebugInfo.h:38-108` (`DebugScopingInfo`, single
    caller of `asKey()` at `lib/BCGen/HBC/DebugInfo.cpp:196`; `llvh::DenseMapInfo`
    supports nested `std::pair`, NOT `std::tuple`, `DenseMapInfo.h:172`).
  - `include/hermes/BCGen/HBC/Bytecode.h:83,262,329` (`BytecodeFunction`,
    `BytecodeModule`, public `getStringLiteralTableMut()` and
    `appendStringMetadataFromStringTable()`).
  - `include/hermes/BCGen/HBC/BCProviderFromSrc.h:31-69,161-170`
    (`CompilationData`, existing `fileAndSourceMapIdCache` at `:48`,
    `allowPersistent()`).
  - `public/hermes/Public/RuntimeConfig.h:65-75`, `API/hermes/hermes.cpp:324-348`,
    `tools/hermes/hermes.cpp:110,218`, `lib/VM/JSLib/eval.cpp:38-150`.

---

## Task 1: Phase 0a — `SemanticResolver` Capture Bits & Shared Loop-Depth Cap

**Files:**
- Modify `include/hermes/Sema/SemContext.h`:
  - Define dependency-neutral `static constexpr uint8_t kMaxFunctionLoopDepth = 3;`
    in `namespace hermes::sema` (zero HBC include, zero header cycle!).
  - `Decl`: add `bool captured = false;` (copy in cloning ctor at `:221`).
  - `LexicalScope`: add `bool hasCapturedDecl = false;`.
  - `FunctionInfo`: add `bool hasLazyChildren = false;`,
    `bool hasDirectBCUnsupported = false;`, `bool usesThis = false;`,
    `uint8_t maxLoopDepth = 0;`.
- Modify `lib/Sema/SemanticResolver.h`, `lib/Sema/SemanticResolver.cpp`:
  - In `resolveIdentifier` (`:1996-2025`) and `resolvePrivateName` (`:2081-2095`):
    when resolving a non-global `Decl` with `!declInCurFunction(decl)`, set
    `decl->captured = true` and `decl->scope->hasCapturedDecl = true`.
  - In `registerLocalEval` (`:2878`): set `curScope->hasCapturedDecl = true`.
  - When visiting any child `FunctionLikeNode` with `isLazyFunctionBody`:
    propagate `hasLazyChildren = true` up enclosing `FunctionInfo`s in the
    current parse unit.
  - Mark `hasDirectBCUnsupported = true` on `curFunctionInfo` for generators
    (`_generator`), `async` functions (`_async`), and Phase-1 ES6 classes /
    `ClassDeclaration` / `ClassExpression` / `SuperNode` / `PrivateNameNode`.
  - Set `curFunctionInfo->usesThis = true` on `ThisExpressionNode` / `SuperNode`.
  - Track active loop depth in `FunctionContext` across `WhileStatement`,
    `DoWhileStatement`, `ForStatement`, `ForInStatement`, `ForOfStatement`,
    updating `curFunctionInfo->maxLoopDepth` saturated at
    `sema::kMaxFunctionLoopDepth` (`3`) **before** narrowing to `uint8_t`.
- Modify `lib/BCGen/HBC/BytecodeGenerator.cpp:114-126`:
  - `static_assert(sema::kMaxFunctionLoopDepth == llvh::maskTrailingOnes<uint32_t>(fLoopDepthWidth));`
    (verifying Sema's saturation matches the 2-bit header field width).
- Add unit tests in `unittests/AST/ResolverTest.cpp` (`HermesASTTests`):
  - `Decl::captured` false for uncaptured locals/params and true for 1-level &
    2-level inner closures/arrows (and sibling uncaptured decl stays false).
  - `LexicalScope::hasCapturedDecl` true on captured decl and `localEval`.
  - `FunctionInfo::hasLazyChildren` propagation from lazy child to parent while
    leaf functions stay `false`.
  - `FunctionInfo::hasDirectBCUnsupported` set on `function*`, `async`, and
    Phase-1 `class`, clear on ordinary ES5/arrow functions.
  - `FunctionInfo::usesThis` set on `this`, clear otherwise.
  - `FunctionInfo::maxLoopDepth` saturates at `3` for 300 nested loops (no
    `uint8_t` wrap-around to `0`).

**Verification & prove-can-fail:**
- Build `HermesASTTests` and `hermesc` in `/tmp/sh-build-asan` and run
  `/tmp/sh-build-asan/unittests/AST/HermesASTTests`.
- Prove-can-fail: temporarily remove saturation before `uint8_t` cast (verify
  300-nested-loop test fails with `maxLoopDepth == 44`) and temporarily skip
  setting `decl->captured` in `resolveIdentifier` (verify capture test fails);
  restore and re-run green.

---

## Task 2: Phase 0b — `StringLiteralTable`, `BytecodeModule`, IR Bridge Primitives, & Skip `SHA1`

**Files:**
- Modify `include/hermes/Utils/Options.h:43`:
  - Add `bool preserveStringIDs{false};` to `BytecodeGenerationOptions`.
- Modify `include/hermes/BCGen/HBC/UniquingStringLiteralTable.h`,
  `lib/BCGen/HBC/UniquingStringLiteralTable.cpp`:
  - Add `uint32_t addStringAndGetID(llvh::StringRef str, bool isIdentifier)`
    handling both fresh insertion and same-unit vs. cross-batch non-identifier
    → identifier upgrade (`UniquingStringLiteralTable.cpp:108-117`).
- Modify `include/hermes/IR/IR.h`, `lib/IR/IR.cpp`:
  - Make `Module::RawStringListHasher` and `using TemplateObjectIDMap = ...;`
    **public** on `Module` (`IR.h:2274-2285`) so `BytecodeModule` can own a
    per-module `std::unique_ptr<Module::TemplateObjectIDMap>` directly.
  - Define **complete** `struct DirectBridgeCache` in `include/hermes/IR/IR.h`
    (frontend layer — `hermesFrontend` has zero HBC dependencies!):
    - `llvh::DenseMap<std::pair<const void *, uint32_t>, VariableScope *> bridgeScopes;`
    - `llvh::DenseMap<VariableScope *, llvh::DenseMap<const sema::Decl *, Variable *>> declMaps;`
    - `llvh::DenseMap<const sema::Decl *, GlobalObjectProperty *> globalProps;`
  - On `VariableScope`: add `bool pinned_{false};`, `bool isBridgedFromDirect_{false};`,
    `const void *bridgeScopeTable_{nullptr};`, `uint32_t bridgeScopeID_{0};`,
    plus `assignFixedSlotIndices(uint32_t numVisible)` asserting all visible
    vars precede hidden vars, setting `numVisibleVariables_ = numVisible`, and
    assigning `indexInVariableList = i` directly (`IR.cpp:654-702` early-returns
    on `numVisibleVariables_ != UINT32_MAX`).
  - On `Module`:
    - Check `!varScope->isPinned()` in `resetForMoreCompilation()` (`IR.cpp:978`).
    - Add `void unpinAndDestroyScopeIfUnused(VariableScope *vs)`: clears
      `pinned_`; if `!vs->hasUsers()`, immediately removes `vs` from its scope
      chain and destroys it; otherwise inserts `vs` into `maybeDeadVariableScopes_`.
    - Add `void eraseFunctionFromAnyList(Function *F)`: clears uses and unlinks
      `F` from whichever intrusive list (`functions_` vs `compiledFunctions_`,
      `IR.cpp:471,511`) it resides in, then destroys `F`.
    - Add `std::unique_ptr<DirectBridgeCache> directBridgeCache_{};` (complete
      type right in `IR.h`!) with `getOrCreateDirectBridgeCache()` /
      `getDirectBridgeCache()`, plus `lookupBridgedDecl(VariableScope *, const sema::Decl *)`
      and `lookupBridgedScope(...)`.
    - Add `uint32_t *externalTemplateIDCounter_{nullptr};` and
      `swapTemplateObjectIDMap(TemplateObjectIDMap &other, uint32_t *sharedCounter)`:
      in `Module::emplaceTemplateObject` (`IR.cpp:836`), on a new insertion
      assign `uint32_t id = externalTemplateIDCounter_ ? (*externalTemplateIDCounter_)++ : templateObjectIDMap_.size() - 1;`
      so Direct and IR share ONE monotonic counter per destination `BytecodeModule`!
- Modify `include/hermes/BCGen/HBC/Bytecode.h`, `lib/BCGen/HBC/Bytecode.cpp`:
  - Move `BytecodeFunction` constructor and **both** `BytecodeModule`
    constructors + destructor out-of-line into `lib/BCGen/HBC/Bytecode.cpp`
    (cleanly supporting owning `unique_ptr` members without incomplete-type
    destruction in `Bytecode.h`).
  - On `BytecodeModule` (noting `getStringLiteralTableMut()` and
    `appendStringMetadataFromStringTable()` are already public at `:329`):
    - Add `bool isDirectMode_{false};` with `isDirectMode()` / `setDirectMode(bool)`.
    - Add `void truncateFunctions(uint32_t newSize)`.
    - Add `void mergeFunctionSources(llvh::ArrayRef<std::pair<uint32_t, uint32_t>> entries)`
      maintaining strict ascending `funcID` order with at most one entry per
      `funcID` (replacing any prior entry for the same `funcID`).
    - Add per-site template ID allocator:
      `uint32_t getOrCreateDirectTemplateObjectID(const char *siteLoc)`,
      `uint32_t &nextTemplateObjectIDMut()`, and
      `Module::TemplateObjectIDMap &getOrCreateIRTemplateObjectIDMap()`.
    - Add direct incremental literal-append helpers (ensuring
      `objShapeTable_[0] = {0, 0}` `SHAPE_TABLE_CACHING_DISABLED`):
      - `uint32_t appendArrayLiteralBuffer(llvh::ArrayRef<DirectLiteralElem> elems)`
      - `std::pair<uint32_t, uint32_t> appendObjectLiteralBuffer(...)`
      - `uint32_t addEmptyObjectShape()` (for `CreateThisForNew` hidden-class
        preallocation when `objShapeTable_.size() <= UINT16_MAX`, else `0`).
- Modify `lib/BCGen/HBC/BytecodeGenerator.cpp:442-452`:
  - Honor `options_.preserveStringIDs` in `collectStrings()` so
    `OptimizeMode::None` is selected on eager mixed modules too.
- Modify `lib/CompilerDriver/CompilerDriver.cpp:1994-2006`:
  - Skip full-file `SHA1` computation when `cl::DumpTarget == Execute`.
- Create `unittests/BCGen/DirectInfraTest.cpp` and **add `DirectInfraTest.cpp`
  to `BCSources` in `unittests/BCGen/CMakeLists.txt:6`**:
  - `addStringAndGetID` same-unit & cross-batch non-ident → ident upgrade.
  - `VariableScope::assignFixedSlotIndices` on valid `[visible a, visible b, hidden h]`
    verifying exact indices `a=0, b=1, h=2`, `getNumVisibleVariables() == 2`,
    and idempotence across `assignIndexToVariables()`.
  - `Module::unpinAndDestroyScopeIfUnused` keeps pinned scopes across
    `resetForMoreCompilation()`, then destroys them immediately on unpin.
  - `Module::emplaceTemplateObject` with `externalTemplateIDCounter_` starting
    at `1` (after Direct issued `0`) assigns `1` rather than colliding on `0`.
  - `BytecodeModule::mergeFunctionSources` maintains ascending `funcID` order
    and replaces duplicate `funcID`s; `truncateFunctions` truncates past
    completed child functions cleanly.

**Verification & prove-can-fail:**
- Build and run `HermesBCGenTests` and `APILeanTests` in `/tmp/sh-build-asan`.
- Prove-can-fail: scramble `assignFixedSlotIndices` to skip `setIndexInVariableList`
  (verify exact slot index assertions fail on `[visible a, visible b, hidden h]`);
  skip `externalTemplateIDCounter_` in `emplaceTemplateObject` (verify ID `0`
  collision fails); break `mergeFunctionSources` dedup (verify duplicate
  `funcID` fails); restore and re-run green.

---

## Task 3: Phase 0c — `DirectMeta.h`, `DebugScopingInfo`, `HBC.cpp`/Debugger Plumbing, Stubs, & Flags

**Files:**
- Create `include/hermes/BCGen/HBC/DirectMeta.h` (MIT header):
  - `DirectScopeID` (`uint32_t`, `kInvalidDirectScopeID = 0`), `EnvSlotRef`,
    `DirectScopeTable` (with `ScopeEntry`, `declSlots`, `primaryScopeID`,
    `fallbackModule`, `ownedBridgeScopes`, `~DirectScopeTable()` erasing both
    `(this, scopeID)` AND `declMaps.erase(vs)` from `ownerMod->directBridgeCache_`
    before calling `ownerMod->unpinAndDestroyScopeIfUnused(vs)` in strict
    reverse creation order!), `DirectCapturedState`, `DirectFunctionMeta`,
    and `DirectBatchTransaction`.
- Create `include/hermes/BCGen/HBC/DirectBCGen.h` and stub
  `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp` (add to `lib/BCGen/HBC/CMakeLists.txt`
  NOW so Task 3 links cleanly; stubs return `nullptr`/`false` and activation
  stays off until Task 4).
- Modify `include/hermes/Sema/SemContext.h`:
  - Add `std::shared_ptr<void> directScopeTable_{};` as the **VERY LAST**
    private member (after `promotedFunctionDecls_`, `decls_`, `scopes_`,
    `functions_`, `parent_`) with `getDirectScopeTable()`/`setDirectScopeTable()`.
- Modify `include/hermes/BCGen/HBC/DebugInfo.h`, `lib/BCGen/HBC/DebugInfo.cpp`:
  - Add `uint32_t directScopeID_{0};` to `DebugScopingInfo` (only `hermesSupport`
    deps for `hermesHBCBackendLean`!), defaulting `uint32_t directScopeID = 0`
    on `forRegister`/`forSpilledSlot`, adding `getDirectScopeID()`, and using
    nested-pair `using MapKeyTy = std::pair<int64_t, std::pair<uint32_t, uint32_t>>;`
    (natively supported by `llvh::DenseMapInfo<std::pair>`!).
- Modify `include/hermes/BCGen/HBC/Bytecode.h`, `lib/BCGen/HBC/Bytecode.cpp`
  (include `DirectMeta.h` in `Bytecode.cpp`, forward-declare `DirectFunctionMeta`
  in `Bytecode.h`):
  - Add `std::unique_ptr<DirectFunctionMeta> directMeta_{};` on
    `BytecodeFunction` (getter/setter, updated `isLazy()`, plus
    `releaseFunctionIR()`).
- Modify `include/hermes/BCGen/HBC/BCProviderFromSrc.h`,
  `lib/BCGen/HBC/BCProviderFromSrc.cpp`:
  - Reuse the **existing** `CompilationData::fileAndSourceMapIdCache` (`:48`).
  - Add `std::shared_ptr<Context> astContext;` and `SMRange globalSourceRange{};`
    on `CompilationData`, populated whenever compilation data is retained
    (`lazy || debug`, copying `Buffer` bytes via `MemoryBuffer::getMemBufferCopy`
    at `BCProviderFromSrc.cpp:170` so retained bytes are always owned even for
    direct `BCProviderFromSrc::create` callers passing borrowed `Buffer`s).
  - Fix `allowPersistent()` to check BOTH `compilationData_.M` and
    `compilationData_.astContext`.
- Modify `include/hermes/BCGen/HBC/HBC.h`, `lib/BCGen/HBC/HBC.cpp`,
  `lib/BCGen/HBC/HBCStub.cpp`:
  - Add `bool directBCGen{false};` to `CompileFlags`.
  - Add **required** (no default `= 0`!) `uint32_t directScopeID` parameter
    alongside `lexicalScopeIdxInParentFunction` on `compileEvalModule`,
    `getVariableCounts`, and `getVariableInfoAtDepth` in BOTH `HBC.cpp` and
    `HBCStub.cpp` (so the compiler verifies every caller wires it!).
  - Update `HBC.cpp` (`findSMLocFromCoords`, `findSMRangeForLine`,
    `coordsInLazyFunction`, `getFunctionInfo`, `getVariableCounts`,
    `getVariableInfoAtDepth`, `compileLazyFunctionWorker`, `compileEvalWorker`)
    to dispatch on `directMeta_` vs `functionIR_`, walking lexical visibility
    FIRST (`sema::LexicalScope` chain) and physical slot lookup SECOND.
- Modify `include/hermes/VM/CodeBlock.h`, `lib/VM/CodeBlock.cpp`,
  `lib/VM/Debugger/Debugger.cpp`, `include/hermes/VM/JSLib.h`,
  `lib/VM/JSLib/eval.cpp`, `public/hermes/Public/RuntimeConfig.h`,
  `include/hermes/VM/Runtime.h`, `lib/VM/Runtime.cpp`, `API/hermes/hermes.cpp`,
  `include/hermes/CompilerDriver/CompilerDriver.h`,
  `lib/CompilerDriver/CompilerDriver.cpp`, `tools/hermes/hermes.cpp`,
  `tools/hdb/hdb.cpp`:
  - Add `F(constexpr, bool, DirectBCGen, false)` and
    `F(constexpr, bool, EnableTDZ, false)` on `RuntimeConfig`, wired through
    `Runtime`, `API/hermes/hermes.cpp:324-348` (`compileFlags_.directBCGen`,
    `compileFlags_.enableTDZ`), `eval.cpp`, `hdb` (`-Xdirect-hbc`), and
    exported from `CompilerDriver.h` into **both** `tools/hermes/hermes.cpp:110`
    (execution) AND `tools/hermes/hermes.cpp:218` (REPL)!
  - Wire `scopingInfo.getDirectScopeID()` explicitly in all 3 debugger callers
    (`Debugger::getLexicalInfo` `:1173`, `Debugger::getVariableInFrame` `:1213`,
    `Debugger::evalInFrame` → `evalInEnvironment` `:74` capturing `directScopeID`
    in the worker lambda), and pass `kInvalidDirectScopeID` from global-eval
    caller `eval.cpp:145`!
  - In `CompilerDriver.cpp:2056`: defer `std::make_shared<Module>(context)`
    into the IR branch **after** `parseJS` + `SemanticResolver::run` so the
    Direct gate (enabled in Task 4) never allocates an IR `Module`!

**Verification & prove-can-fail:**
- Build `hermes`, `hermesc`, `hdb`, `HermesBCGenTests`, `APITests`,
  `APILeanTests` in `/tmp/sh-build-asan`.
- Run `APITests --gtest_filter='*Debugger*'`, `APILeanTests`, `HermesBCGenTests`.
- Add unit tests in `unittests/BCGen/DirectInfraTest.cpp` verifying:
  - `DebugScopingInfo::asKey()` distinguishes identical `(envLocation, lexScopeIdx)`
    with different `directScopeID`.
  - `~DirectScopeTable()` runs before `SemContext` arenas destroy and erases
    BOTH `(table, scopeID)` AND `declMaps[vs]` from `Module::directBridgeCache_`
    with zero ASan errors.
- Prove-can-fail: drop `directScopeID` from `MapKeyTy` (verify dedup test
  fails) and skip `declMaps.erase(vs)` in `~DirectScopeTable()` (verify stale
  cache entry assertion fails); restore and re-run green.

---

## Task 4: Phase 1a — `DirectBCGen` Core Skeleton, Pre-Pass, Environments, Params, Direct `eval`, & Basic Expressions/Statements

**Files:**
- Implement `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Create `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Create `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Create `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Create `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify `lib/BCGen/HBC/CMakeLists.txt` (add the 3 new `.cpp` files to
  `hermesHBCBackend`).
- Wire activation in `CompilerDriver.cpp` (after Sema: `cl::DirectBCGen &&
  !cl::Typed && cl::BytecodeFormat == HBC && !context->getUseCJSModules() &&
  cl::BaseBytecodeFile.empty() && cl::DumpTarget >= DumpBytecode &&
  !program->getSemInfo()->hasDirectBCUnsupported`) and `BCProviderFromSrc.cpp`
  (`compileFlags.directBCGen && !runOptimizationPasses &&
  !compileFlags.requireSingleFunction && !program->getSemInfo()->hasDirectBCUnsupported`).
  Keep an explicit temporary eligibility gate in Task 4 (`!lazy && debug < ALL &&
  isTask4Supported(program)` rejecting constructs scheduled for Tasks 5–8)
  which is progressively widened in Tasks 5–8 and removed completely in Task 8.

**Implemented in Task 4:**
- `DirectBatchTransaction` (eager Direct commit & rollback).
- `DirectFuncEmitter` O(|decls|) pre-pass:
  - Root scope materialization decision, visible-prefix `[0..numVisibleSlots)`
    / hidden-suffix `[numVisibleSlots..envSize)` layout in `DirectScopeTable`.
  - Fixed local registers (`r_args` FIRST so `< 256`, sibling block watermark,
    `globalReturnReg` for `Program`/`eval`), monotonic `nextReg` +
    `freeTempRegs`, 3 register ownership classes (`isTemp`, `isImmutable`,
    canonical mutable VM state, user `LocalReg`).
- Environment creation (`CreateTopLevelEnvironment`, `CreateFunctionEnvironment`,
  `GetParentEnvironment + CreateEnvironment`), intermediate non-materializing
  `CreateClosure` (`r_undef` vs `GetParentEnvironment 0`), outer env lookup.
- Formal parameter initialization using encoded operand `uint32_t paramIdx = i + 1`
  (where `0` is `this`, zero-based formal parameter `0` is `1`, and zero-based
  formal parameter `255` is `256`): emit `LoadParam(dst, paramIdx)` when
  `paramIdx <= 255` and **`LoadParamLong(dst, paramIdx)`** when `paramIdx > 255`
  (`BytecodeList.def:751-756`). Global `var`/`function` `DeclareGlobalVar`
  (`ESTreeIRGen-func.cpp:969-991`), hoisted function declarations.
- Minimal `Label` forward/backward branch fixups (`Label`, `bindLabel`,
  `emitJmpLong`, `emitCondJmpLong`) needed by logical (`&&`/`||`/`??`),
  conditional (`?:`), optional chaining (`?.`), and direct `eval` identity
  branching (extended with full loop/`switch`/labeled `GotoLabel` support in
  Task 5).
- `FunctionHeader` (final + lazy-stub headers: `ParamCount`, `ProhibitInvoke`
  including generators, `Kind`, `StrictMode`, `LoopDepth` saturated to `3`,
  property caches `0..254` with `255` sentinel) and `FunctionSourceTable`
  (`ShowSource` with surrogate UTF-8 normalization, `HideSource`, `Sensitive`).
- Basic expressions & statements:
  - Literals (`undefined`, `null`, `bool`, numeric with `-0.0` →
    `LoadConstDouble(-0.0)`, string via `addStringAndGetID` + pointer caches).
  - Identifier load/store (local reg, env slot, global `GetById`/`TryGetById`/
    `PutById`/`TryPutById`).
  - Unary, binary, logical (`&&`, `||`, `??`), conditional (`?:`), sequence,
    member (`GetById`/`GetByVal`/`GetByIndex`), optional chaining (`?.`),
    assignment (`=`, compound, logical assignment), update (`++`/`--`),
    `typeof`, `delete`, `in`, `instanceof`, destination-driven `genExpr` +
    mutable-local alias guard.
  - `Program` (`globalReturnReg`), `BlockStatement`, `ExpressionStatement`,
    `VariableDeclaration`, `FunctionDeclaration`/`FunctionExpression`/
    `ArrowFunctionExpression`, `ReturnStatement`, `EmptyStatement`,
    `DebuggerStatement`.
  - Basic calls (`Call1..4`, `Call` with `MovLong` + `callArgFixups_`; **every**
    call including `Call1..4` updates `maxCallArgs`, `Interpreter.cpp:1195`!),
    AND **direct `eval(...)`** with runtime identity check
    (`GetBuiltinClosure(BuiltinMethod::globalThis_eval)` + `JStrictNotEqualLong`
    → `DirectEval dst, arg0, strictMode` vs normal call, matching
    `ESTreeIRGen-expr.cpp:536,2059-2100`!).

**Verification & prove-can-fail:**
- Build `hermes` and `hermesc` in `/tmp/sh-build-asan`.
- Add `test/BCGen/HBC/Direct/basic-fastpath.js` with explicit `RUN:` lines:
  - `RUN: %hermes -Xdirect-hbc -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s`
  - `RUN: %hermes -Xdirect-hbc %s | %FileCheck --check-prefix=CHKRUN %s`
  - Checks: leaf function emits zero `Create*Environment`/`LoadFromEnvironment`
    (proving Direct ran, not `-O0` IR!), intermediate `A -> B -> C` emits
    `GetParentEnvironment 0`, `x = x + (x = 1)` and `f(x, x = 2)` alias safety,
    `-0.0` (`1 / x === -Infinity`), `var g;` global declaration, direct `eval`
    identity check (both real `eval` with strict mode AND shadowed/replaced
    `eval`), `"show source"` / `"hide source"` `Function.prototype.toString()`.
    *(The 260-formal-parameter `LoadParamLong` boundary test runs in Task 6
    `wide-mode.js` once both Task 5's `CallWithNewTargetLong` and Task 6's
    wide-mode spilling are implemented.)*
- Run focused lit: `LIT_FILTER="Direct/basic-fastpath" LIT_OPTS="-j16" cmake --build /tmp/sh-build-asan --target check-hermes`.
- Prove-can-fail: break alias guard (verify `x = x + (x = 1)` fails) and break
  `B`'s `GetParentEnvironment 0` (verify `C()` fails); restore and re-run green.

---

## Task 5: Phase 1b — Control Flow, Switches, Exception Handlers, Loops, Calls/`new`/Spread, Literals, Destructuring, TDZ, & Peepholes

**Files:**
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Widen Task 4's temporary gate to allow all ES5 + core ES6 constructs (still
  gating `wideMode`, `DebugInfoSetting::ALL`, `-lazy`, and nested fallback until
  Tasks 6–8).

**Implemented in Task 5:**
- **Control flow & labels:** `Label` (`Addr8` backward, unshrunk `*Long` forward),
  `GotoLabel` table, `genCondBranch` (fused compare-branches, NaN-safe negation,
  `JmpTypeOfIs`), `if`/`else`, `while`, `do-while`, `for`, `for-in`
  (`GetPNameList`/`GetNextPName` with pre-initialized `idx`/`size` and fresh
  loop-owned `base` temp), `for-of`, `break`/`continue`/`LabeledStatement`.
- **Per-iteration block-scoped loops (`enableES6BlockScoping`):**
  - `while`/`do-while` capturing body block envs (obtaining `r_parentEnv` via
    `GetParentEnvironment 0` when `S_root` unmaterialized and
    `incomingEnvDepth > 0`, else `CreateTopLevelEnvironment`).
  - `for (let/const ...)`: separate header vs. body capture paths.
  - `for (let/const lhs in/of rhs)`: check `lhs`, `rhs`, and `body`; head TDZ
    init env before `rhs`, fresh per-iteration env before `lhs` (siblings under
    enclosing env).
- **Switch statements + direct switch-table finalization (`P == 0` in Task 5,
  extended for `P > 0` in Task 6):**
  - Implement table serialization and `updateTableOffset` directly on
    `DirectFuncEmitter` (using `BytecodeInstructionGenerator` / `std::vector<opcode_atom_t>`,
    NOT calling `BytecodeFunctionGenerator`'s private ctor!), patching offsets
    BEFORE appending 4-byte-aligned `jumpTable_` + `stringSwitchTable_` and
    setting `BytecodeSizeInBytes = bodyOpcodes_.size()`.
  - Deduplicate literal case keys keeping **first** target (keying integers by
    `uint32_t` so `-0` maps to `0`), emit all bodies in source order for
    fall-through, `UIntSwitchImm`/`StringSwitchImm` thresholds, comparison-chain
    mutable-`LocalReg` discriminator snapshot.
- **Exception handlers (`SurroundingTry`) for `try`/`catch`/`finally`, `for-of`,
  and `ArrayPattern`:**
  - Save `{outer, depth, savedLexScope, savedDirectScopeID, savedEnvReg,
    savedEnvIdx, curRangeStart, catchLabel, ranges, genFinalizer}`.
  - Sequential per-try close on `return`/`break`/`continue` (closing ONLY `try_i`
    immediately before `try_i->genFinalizer`, keeping `try_{i+1}..try_k` open;
    explicit `throw` inside `finally` emits plain `Throw`, NOT recursive
    finalizer re-emission; reopen `curRangeStart = curLoc` on EVERY exited try
    after transfer; sort collected handlers by descending `depth`).
  - **`for-of` vs `ArrayPattern` close distinction (`ESTreeIRGen-stmt.cpp:918-948`):**
    - `for-of`: `IteratorBegin`/`IteratorNext` stay outside this loop's own
      close handler; the protected binding and body run inside; **`continue`
      targeting this `for-of` loop leaves the iterator OPEN**; `break`, `return`,
      `throw`, or `continue` targeting an outer loop calls `IteratorClose(iter,
      isException)`.
    - `ArrayPattern`: `IteratorBegin` outside this pattern's handler (keeping
      any outer `ArrayPattern`'s handler active on nested patterns!); for each
      element, evaluate side-effectful member lvalues (`obj[prop]`) inside this
      pattern's handler BEFORE temporarily closing ONLY this pattern's span
      around `IteratorNext`; on catch `JmpUndefined iter` + `IteratorClose(iter,
      true)` + `Throw`; on normal completion `JmpUndefined iter` +
      `IteratorClose(iter, false)`.
- **Complete calls, `new`, spread, & non-simple parameters:**
  - Non-spread `new C(a, b)`: eval `callee` & explicit args →
    `CreateThisForNew(thisObj, callee, protoReadCacheIdx, shapeIdx)` → copy
    outgoing args (`arg[0] = thisObj`) → `Construct`/`CallWithNewTarget[Long]` →
    `SelectObject(dst, thisObj, retVal)`.
  - Spread `new C(...args)` → `HermesBuiltin_apply(callee, args)` (2 explicit
    args); spread `f(...args)` / `obj.m(...args)` → `HermesBuiltin_apply(callee,
    args, thisVal)` (3 explicit args); spread direct `eval(...args)` preserves
    runtime identity check + `DirectEval(args[0], strictMode)` vs
    `HermesBuiltin_apply`.
  - `argCount > 255` plain calls (`undefined` `newTarget` + `argCount` reg →
    `CallWithNewTargetLong`); `CallBuiltin*` reserves implicit `this` slot in
    `maxCallArgs` while skipping `MovLong` for `i == 0`; widened `uint64_t`
    `frameSize + CalleeExtraRegistersAtStart` overflow check.
  - Non-simple parameter lists (`!semInfo->simpleParameterList`): default params
    with param-scope TDZ, rest params (`HermesBuiltin_copyRestArgs`),
    destructured params, and separate body `var` bindings initialized from
    matching params when `semInfo->hasParameterExpressions`.
- **Literal buffers, RegExp, tagged templates, BigInt, special bindings, TDZ,
  Annex B, & peepholes:**
  - Array/Object literal buffers (`NewArrayWithBuffer[Long]`,
    `NewObjectWithBuffer[Long]`/`AndParent`, `PutOwnBySlotIdx`, getters/setters,
    `__proto__`, `HermesBuiltin_arraySpread`, `HermesBuiltin_copyDataProperties`).
  - RegExp (`CreateRegExp` + `getOrderedGroupNames()` UTF-8 surrogate encoding +
    `HermesBuiltin_initRegexNamedGroups`).
  - Tagged templates (per-site `SMLoc` ID via `bm.getOrCreateDirectTemplateObjectID`,
    `HermesBuiltin_getTemplateObject`, ES-spec tag-before-substitutions order
    with owned temp copies for tag & receiver).
  - BigInt (`bigint::ParsedBigInt::parsedBigIntFromNumericValue(...)`,
    `bigint::tooManyBytes` warning at `SMLoc`, `bm.addBigInt(std::move(*parsed))`,
    `LoadConstBigInt[LongIndex]` at use site).
  - `this`, `new.target` (stored when `containsArrowFunctions || (debugMode &&
    isLegacyClassConstructor)`), `arguments` (canonical short `r_args` allocated
    on `usesArguments || containsArrowFunctionsUsingArguments`,
    `Decl::Special::Arguments` guard on BOTH non-arrow AND arrow functions).
  - 3-state physical-binding TDZ lattice `{Uninit, MaybeInit, DefInit}` (join
    at branches, switches, loops, and throwing instructions inside `try` →
    `catch`/`finally`; `DK_Warning` in `test262` else `DK_Error` on straight-line
    `Uninit`; runtime `ThrowIfEmpty` on `MaybeInit`; `const` RHS-before-TDZ-before-
    `TypeError`; sloppy `FunctionExprName` silent no-op).
  - Annex B promoted block functions (store to both decls on block entry; never
    skip a dead branch containing a `FunctionDeclarationNode` or promoted decl).
  - Peepholes: `x | 0` → `ToInt32`, `x >>> 0` → `ToUint32`, unary/binary
    literal constant folding, Annex-B-safe constant-condition branch skipping,
    `obj[k]` (`0..255`) → `GetByIndex`.

**Verification & prove-can-fail:**
- Build `hermes` in `/tmp/sh-build-asan`.
- Add `test/BCGen/HBC/Direct/control-flow-and-es6.js` with explicit `RUN:` lines:
  - `RUN: %hermes -Xdirect-hbc -Xes6-block-scoping -Xenable-tdz -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s`
  - `RUN: %hermes -Xdirect-hbc -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --check-prefix=CHKRUN %s`
  - Covers: per-iteration `while { let }`, `for (let)`, `for (let [x = () => x] of rows)`,
    `for (let x in rhs)` TDZ; `for-of` `continue` (iterator stays open!) vs
    `break` (closes); nested `let [[a]] = outerIter` where `innerIter.next()`
    throws (inner `return` NOT called, outer `return` IS called); nested
    `try { try { return 1; } finally { throw 2; } } catch (e) { return e; }`
    returning `2` + conditional return reopening all tries; switch duplicate
    literal cases + fall-through + comparison-chain discriminator snapshot;
    `new C(mutateCPrototype())` (proving explicit args run before
    `CreateThisForNew`'s prototype read) + primitive vs object return
    (`SelectObject`); `obj.m(1, ...arr, 2)` (observable `this === obj` + mixed
    args) + spread `new C(1, ...arr, 2)` + 260-arg plain call; default/rest/
    destructured params + `hasParameterExpressions` body `var`; tagged templates
    (`tag\`x\` === tag\`x\` === false`, loop reuse `=== true`,
    `` obj.tag`${obj = other}` ``); RegExp named groups (including duplicates);
    BigInt literals; Annex B `if (0) { function f() {} }`; TDZ & `const` RHS
    ordering; sloppy `(arguments) => arguments.length` vs captured `arguments`;
    Direct-specific `%FileCheck` (`JNotLessLong`, `ToInt32`, `GetByIndex`, zero
    `CreateEnvironment` on leaf).
- Run focused lit: `LIT_FILTER="Direct/control-flow-and-es6" LIT_OPTS="-j16" ...`.
- Prove-can-fail: break `SelectObject` on `new`, break `for-of` `continue`
  keeping iterator open, break outer handler staying open during nested
  `IteratorNext`, break switch discriminator snapshot, and verify each assertion
  fails; restore and re-run green.

---

## Task 6: Phase 1c — Prepended `constPrologue_` & Wide-Mode Spilling (`> 256` Body Regs)

**Files:**
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`, `-stmt.cpp`
- Remove Task 4's temporary register-count/syntax gate (leaving only
  `DebugInfoSetting::ALL`, `-lazy`, and nested fallback gated until Tasks 7–8).

**Implemented in Task 6:**
- **Prepended `constPrologue_` join-point contract:**
  - Strict non-allocating allowlist: ONLY `GetGlobalObject`, valid short
    `GetParentEnvironment` (`d < incomingEnvDepth && dst < 256`), and
    `LoadConst{Undefined, Null, True, False, Zero, UInt8, Int, Double}` (NEVER
    `LoadConstString*` or `LoadConstBigInt*`).
  - Cache selection policy & budgets:
    - Always cache `GetGlobalObject` on first global access (if `nextReg < 192`).
    - Cache `{undefined, 0, 1, true, false, null}` and numeric constants (never
      strings) when `curLoopDepth > 0` OR on their **second** occurrence in the
      function.
    - Budget cap: `nextReg < 160` in normal mode; in wide mode, allow short
      cached constants only while `nextReg < 256` (when `fixedLocalEnd < 200`),
      never allocating cached constants at `>= 256`.
  - Bit-exact `ConstKey` (`llvh::DoubleToBits` + canonical NaN `0xfff8000000000000`,
    monotonic `nextReg++`, `isImmutable = true`, never recycled).
  - Exact post-concatenation order:
    1. Patch `callArgFixups_` in `bodyOpcodes_` (after widened `uint64_t`
       overflow check).
    2. Build `constPrologue_` (`P` bytes) and concatenate `constPrologue_ +
       bodyOpcodes_` (`P + B` bytes).
    3. Shift exception handlers and debug locations by `+P`.
    4. Compute switch displacements in body coordinates `(targetBodyOff -
       instBodyOff)`, patch `UIntSwitchImm`/`StringSwitchImm` via
       `updateTableOffset` at `instFinalOff = instBodyOff + P` **while
       `finalOpcodes.size() == P + B`**.
    5. Finalize `BytecodeSizeInBytes = P + B` and append 4-byte-aligned
       `jumpTable_` + `stringSwitchTable_`.
- **Wide-mode (`> 256` body registers) retry & spilling:**
  - Trigger on first register index `256` (`maxBodyReg > 256`); discard
    function-local buffers only, reuse `compiledChildIDs_` map (zero duplicate
    child IDs), re-emit with `wideMode = true`, `scratchEnd = 5` (`r0..r4`),
    canonical short `r_args` at `r5`, `Call4` → `Call` downgrade.
  - Complete per-opcode writable operand table (`GetPNameList(iter: Out, base:
    InOut, idx: InOut, size: InOut)` with VM-order write-back `base, idx, size,
    iter`; `GetNextPName(prop: Out, iter: In, base: In, idx: InOut, size: In)`;
    `IteratorBegin(iter: Out [write-only, no reload], srcOrNext: InOut)`;
    `IteratorNext(dst: Out, iter: InOut, srcOrNext: In)`;
    `GetArgumentsPropByVal*` / `ReifyArguments*` using non-spilling short `r5`).

**Verification & prove-can-fail:**
- Build `hermes` in `/tmp/sh-build-asan`.
- Add `test/BCGen/HBC/Direct/prologue-alignment.js` with explicit `RUN:` lines:
  - `RUN: %hermes -Xdirect-hbc -dump-bytecode -pretty=0 %s | %FileCheck --check-prefix=CHKBC %s`
  - `RUN: %hermes -Xdirect-hbc %s | %FileCheck --check-prefix=CHKRUN %s`
  - Covers:
    - Three functions with `%FileCheck`-verified raw byte offsets proving
      `P % 4 == 1, 2, 3`, each containing **both** a 12-case `UIntSwitchImm`
      (with duplicates) AND a 12-case `StringSwitchImm` AND a `try/catch` that
      actually throws across the shifted handler boundary.
    - Function using **both** `+0.0` and `-0.0` inside a loop: `%FileCheck`
      verifies BOTH `LoadConstZero` and `LoadConstDouble -0` appear inside
      `[0, P)` and their distinct prologue registers feed uses inside the loop,
      paired with runtime `1 / pos === Infinity` and `1 / neg === -Infinity`!
    - Function using a string literal inside a loop: `%FileCheck` verifies
      `LoadConstString` is emitted AFTER `[0, P)` (inside the loop body, never
      in `constPrologue_`).
- Add `test/BCGen/HBC/Direct/wide-mode.js` with explicit `RUN:` lines:
  - `RUN: %hermes -Xdirect-hbc -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s`
  - `RUN: %hermes -Xdirect-hbc %s | %FileCheck --check-prefix=CHKRUN %s`
  - 280+ live locals with `%FileCheck` asserting:
    - `GetPNameList` operand 2 (`base` on `"ab"`) at `N >= 256` has BOTH
      `MovLong rS, rN` before and `MovLong rN, rS` after, yielding `["0","1"]`.
    - `IteratorBegin` write-only iterator result at `N >= 256` has
      `MovLong rN, rS` after with NO prior reload.
    - `Call4` downgraded to `Call`.
    - Prototype getter on `Object.prototype[0]` saving `this` and throwing,
      called via `arguments[0]` in wide function invoked with 0 explicit args
      (`f()`), asserting `arguments === savedReceiver` in `catch`.
    - 260-formal-parameter callee `function f(p0, ..., p259)` invoked with 260
      arguments verifying `p254` (`LoadParam 255`), `p255` (`LoadParamLong 256`),
      and `p259` (`LoadParamLong 260`) via both `%FileCheck` and runtime sum!
- Prove-can-fail: collapse `+0.0`/`-0.0` in `ConstKey` (verify BOTH `%FileCheck`
  and `-Infinity` fail); append switch tables before `updateTableOffset` (verify
  switch dispatch fails); omit `GetPNameList` op2 write-back (verify `for-in` on
  `"ab"` fails); restore and re-run green.

---

## Task 7: Phase 1d — Full `DebugInfoSetting::ALL`, Lazy Compilation, & Debugger `evalInFrame`

**Files:**
- Extend `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Extend `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`, `-stmt.cpp`, `-expr.cpp`
- Modify `lib/BCGen/HBC/HBC.cpp` (wire `compileLazyFunctionWorker` and
  `compileEvalWorker` into `generateBytecodeFunctionLazyDirect` and
  `generateBytecodeModuleForEvalDirect`, re-checking
  `funcNode->getSemInfo()->hasDirectBCUnsupported` after lazy re-parse, and
  calling `semCtx_.clearPromotedDecls()` on both success and error exits
  releasing a lazy AST!).
- Unlock `DebugInfoSetting::ALL` and `compileEvalModule` in
  `CompilerDriver.cpp` and `BCProviderFromSrc.cpp` (keep general `-lazy`
  compilation gated to IR AND force eager parsing inside Direct
  `compileEvalWorker` in Task 7 until Task 8 wires lazy re-parse → per-function
  IR fallback, so Task 7 never turns any valid lazy JS or large debugger eval
  with an unsupported body into a compile error!).
- Extend `unittests/API/DebuggerTest.cpp` with Direct-mode debugger tests.

**Implemented in Task 7:**
- All 4 `DebugInfoSetting` levels (`NONE`, `THROWING`, `SOURCE_MAP`, `ALL`).
- `DebugInfoSetting::ALL` exact invariants:
  - Statement numbering: increment at `genStatement` AND per
    `VariableDeclaratorNode` (`let a = f(), b = g()`); carry `for` init's final
    statement count into `test` & `update`, advancing on body (`step-for.js`).
  - Entry-state `DebugSourceLocation` records (never `line = 0` gaps) on branch
    targets, `Catch` entry (before catch-param store), `AsyncBreakCheck`,
    **`Ret`** (including implicit epilogue), every JS-reentrant op (`Call*`
    including param default calls, property get/set/delete/`in`/`instanceof`,
    coercions), and every non-reentrant/synthesized throwing op (`Throw`,
    `ThrowIfEmpty`, `ThrowIfHasRestrictedGlobalProperty`, `throwTypeError`,
    `LoadConstBigInt*`, `CreateRegExp`).
  - Outer `curEnvIdx_` stays live during inner `CreateEnvironment` + wide-mode
    spill store (`envIdx = 0` strictly before root env exists); sloppy
    `LoadThisNS` placed after root env publication + debug record.
  - `AsyncBreakCheck` once after root `Create*Environment` (+ wide spill) and
    before every backward jump.
  - Staged debug data inside `DirectBatchTransaction`, interning filenames and
    `(envLocation, {lexScopeIdx, directScopeID})` `DebugScopingInfo` into
    `DebugInfoGenerator` using `CompilationData::fileAndSourceMapIdCache` ONLY
    at batch commit (honoring `stripSourceMappingURL`, magic URLs, and
    `line = 0` gaps on non-pause transitions, finalizing filenames via
    `std::move(debugInfoGen).generate()`).
- `generateBytecodeFunctionLazyDirect`:
  - Lazy stub `DirectFunctionMeta` (`Kind::Lazy`), lazy-stub `FunctionHeader`,
    and lazy compilation inside `DirectBatchTransaction` with full rollback
    (`truncateFunctions`, string flush, guarded `setBytecodeModuleRefs()`,
    error cached on untouched stub). Exercised directly in Task 7 via C++ unit
    tests on Direct-eligible lazy functions (while general CLI/API `-lazy`
    dispatch unlocks in Task 8 alongside per-function IR fallback for lazily
    reparsed unsupported bodies!).
- `generateBytecodeModuleForEvalDirect`:
  - `CompiledEval` metadata persisting `thisSlot`/`newTargetSlot` ONLY when
    `isArrow || isNestedInDerivedCons` (`ESTreeIRGen-func.cpp:1563-1567`);
    arrow-shaped vs. incoming-frame eval; `hasSuperBinding` passed to
    `SemanticResolver::runInScope`; fresh `FileAndSourceMapIdCache` per eval
    `BytecodeModule`.

**Verification & prove-can-fail:**
- Build `hermes`, `hdb`, `APITests` in `/tmp/sh-build-asan`.
- Add Direct-mode debugger tests in `unittests/API/DebuggerTest.cpp` (using
  `RuntimeConfig::Builder().withDirectBCGen(true)` and `.withEnableTDZ(true)`
  for the TDZ fixture!):
  - Eager & lazy breakpoints after caller destroys input source buffer; eval
    breakpoint with `//# sourceURL`.
  - Statement stepping (`let a = f(), b = g()`, `for` loop single header stop).
  - **Decoded `Ret` location & async-break test:** decode raw delta-encoded
    `DebugInfo` location records (`DebugInfo::viewData()`) to assert an
    **explicit** location entry at `address == retPC` with the closing-brace
    line and outer `envIdx` (cannot pass via inherited preceding record!), plus
    runtime async break requested **after** pausing inside the body so the
    async break fires on `Ret`!
  - Pause-on-throw at `Throw` and at `ThrowIfEmpty` (with `withEnableTDZ(true)`
    on the runtime compiling the stopped function!).
  - Variable inspection across nested block scopes, `for (let)` header vs. body
    physical environments, closures, and `> 256`-register functions.
  - `evalInFrame` reading & mutating locals, outer captures, `this`, and
    `new.target` in regular functions and arrow functions.
- Add Direct debugger lit tests in `test/BCGen/HBC/Direct/debugger-hdb.js` with
  `REQUIRES: debugger` and explicit `RUN: %hdb -Xdirect-hbc %s < %s.debug | %FileCheck %s`,
  plus a C++ Direct-lazy unit test in `unittests/BCGen/DirectInfraTest.cpp`
  (and `DebuggerTest.cpp` calling `generateBytecodeFunctionLazyDirect` /
  `compileLazyFunction` on a Direct-only lazy module, asserting the lazy stub
  carries `bcFunc->getDirectMeta() != nullptr && bcFunc->getFunctionIR() == nullptr`
  and resolves lazy breakpoints cleanly). *(The CLI `-O0 -lazy -Xdirect-hbc`
  lit test `lazy-direct.js` is added in Task 8 once general `-lazy` unlocks
  with IR fallback!)*
- Run `APITests --gtest_filter='*Debugger*'` and focused `Direct/` lit tests.
- Prove-can-fail: delete the `Ret` debug record (verify decoded `retPC` entry
  test fails!), break `for` header statement ID sharing (verify `step-for`
  stepping fails!), break `CompiledEval` ordinary-function `thisSlot` filter
  (verify regular-frame `eval("this")` fails!); restore and re-run green.

---

## Task 8: Phase 1e — Per-Function IR Fallback, Captured-Scope Bridge, & Mixed-Module Lazy/Eval

**Files:**
- Modify `lib/IRGen/ESTreeIRGen.h`, `lib/IRGen/ESTreeIRGen.cpp`,
  `lib/IRGen/ESTreeIRGen-func.cpp`, `include/hermes/IRGen/IRGen.h`,
  `lib/IRGen/IRGen.cpp`:
  - Make `ESTreeIRGen::getDeclData` and `getLexicalScopeData` non-static member
    methods consulting `Mod->directBridgeCache_` (`globalProps` even when
    `curBridgeParentVarScope_ == nullptr`, plus `declMaps`/`bridgeScopes` along
    `curBridgeParentVarScope_`!) before reading `customData`.
  - Add `Module::getOrCreateDirectDummyTopLevel()` giving the dummy top-level IR
    `Function` **module lifetime** from creation (NEVER enrolled in
    `tx.batchFallbackIRFuncs`, so rollback never leaves `Module::topLevelFunction_`
    dangling!).
  - Update `emitLazyGlobalDeclarations()` (`ESTreeIRGen-func.cpp:1027`): when
    `Mod->directBridgeCache_` is present, populate `globalProps` (preserving
    declaredness!) without touching shared `decl->customData` and without
    asserting on Direct-declared globals.
  - Add `ESTreeIRGen::doDirectFallbackFunction(...)` seeding
    `curBridgeParentVarScope_` BEFORE calling `emitLazyGlobalDeclarations()`,
    compiling the fallback `FunctionLikeNode` + nested children via
    `drainCompilationQueue()`, and enrolling every newly created IR `Function*`
    into `tx.batchFallbackIRFuncs` as IRGen creates it.
  - Carry optional `VariableScope *bridgedStoppedVarScope = nullptr` through
    `generateEvalIR` → `ESTreeIRGen::doItInScope()` (`ESTreeIRGen.cpp:226`):
    when non-null (standalone eval-root fallback in `evalMod`), seed
    `curBridgeParentVarScope_ = bridgedStoppedVarScope` directly without calling
    `getLexicalScopeData(stoppedLexScope)`. For debugger eval inside an
    IR-fallback function, `doItInScope()` reads the IR-owned
    `stoppedLexScope->customData` and seeds `curBridgeParentVarScope_`.
  - Add optional `llvh::SmallVectorImpl<Function *> *outCreatedFuncs = nullptr`
    sink on `generateLazyFunctionIR` enrolling every newly created IR
    `Function*` (root + eager/lazy children) as IRGen creates them — BEFORE
    diagnostic checks can return early! In `ESTreeIRGen::doLazyFunction`
    (`ESTreeIRGen.cpp:333`), seed `curBridgeParentVarScope_ =
    lazyDataInst->getParentVarScope()` BEFORE calling
    `emitLazyGlobalDeclarations()` or resolving outer declarations so lazy
    compilation inside an IR-fallback function reads `Mod->directBridgeCache_`!
- Modify `lib/BCGen/HBC/ISel.h`, `lib/BCGen/HBC/ISel.cpp`,
  `lib/BCGen/HBC/BytecodeGenerator.h`, `lib/BCGen/HBC/BytecodeGenerator.cpp`:
  - Add optional `DirectBatchTransaction *tx = nullptr` pre-publication staging
    mode on `HBCISel` and `BytecodeFunctionGenerator`:
    - When `tx != nullptr`: `HBCISel` stages raw `{SMLoc, statement,
      DebugScopingInfo, offset}` into `tx->stagedDebugData` WITHOUT calling
      `debugInfoGen.addScopingInfo(...)`, `obtainFileAndSourceMapId(...)`, or
      `appendSourceLocations(...)`!
    - The outer `generateFallbackFunctions` loop stages detached
      `BytecodeFunction`s (`setFunctionIR(nullptr)`) and `{funcID, sourceStrID}`
      pairs into `tx` WITHOUT calling `bm_.setFunction(...)` or
      `bm_.addFunctionSource(...)` before commit!
  - Implement **single-pass batch lowering schedule** (`generateFallbackFunctions`):
    1. Complete ALL Direct functions in the batch worklist first, collecting all
       fallback requests into `tx.pendingFallbacks`.
    2. Enter an RAII `ScopedTemplateObjectMapSwap` guard (swapping
       `fallbackModule`'s `templateObjectIDMap_` with
       `bm.getOrCreateIRTemplateObjectIDMap()` and setting
       `externalTemplateIDCounter_ = &bm.nextTemplateObjectIDMut()`,
       **unconditionally restoring BOTH on scope exit on success OR failure!**).
       Enter this exact same RAII guard BEFORE `generateLazyFunctionIR` on the
       mixed-module lazy IR route too (`ESTreeIRGen-expr.cpp:3677` allocates
       template IDs during IRGen!).
    3. Run `doDirectFallbackFunction` for EVERY pending fallback root in
       `tx.pendingFallbacks`, recording `{rootIRFunc, reservedFuncID}` in
       `tx.reservedFallbackFuncIDs` and enrolling all created IR `Function*`s
       into `tx.batchFallbackIRFuncs`.
    4. Run **ONE** `lowerModuleIR` pass over `fallbackModule` (avoiding any
       `isLowered_` conflict across multiple fallback siblings!), diffing
       `fallbackModule`'s function set before/after lowering to enroll any
       lowering-added IR functions into `tx.batchFallbackIRFuncs` with fresh IDs.
    5. Emit each function in `tx.batchFallbackIRFuncs` via `generateBytecodeFunction`
       in staging mode (`OptimizeMode::None`, `preserveStringIDs = true`,
       `initializeSerializedLiteralsLazy`), storing `{funcID, std::move(bcFunc),
       retainedIRFunc}` in `tx`!
    6. On commit:
       - Intern staged debug data into `DebugInfoGenerator` and patch each
         staged `BytecodeFunction`'s committed `DebugOffsets`
         (`bcFunc->setDebugOffsets(...)`).
       - Restore retained IR ownership (`bcFunc->setFunctionIR(retainedIRFunc)`
         for IR lazy stubs and `DebugInfoSetting::ALL` eval functions so
         `isLazy()` and `compileEvalWorker` work identically, `Bytecode.h:154`,
         `HBC.cpp:260`!).
       - Install staged `BytecodeFunction`s into `bm` (installing the lazy root
         replacement at `lazyFuncID` **last**), merge sorted
         `FunctionSourceTable` entries into `bm`, flush strings, guarded
         `setBytecodeModuleRefs()`, and
         `if (fallbackModule) fallbackModule->resetForMoreCompilation()`.
    7. On rollback: discard `tx` staged buffers, `bm.truncateFunctions(numFuncsBefore)`,
       clear cross-function uses and call `fallbackModule->eraseFunctionFromAnyList(F)`
       for every `F` in `tx.batchFallbackIRFuncs` (leaving the dummy top-level
       function intact!), `if (fallbackModule) fallbackModule->resetForMoreCompilation()`,
       flush strings, and guarded `setBytecodeModuleRefs()`.
- Extend `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp` and `lib/BCGen/HBC/HBC.cpp`:
  - Implement `buildDirectIRBridge(Module &destMod, DirectScopeTable &table, DirectScopeID scopeID)`
    storing bridged `VariableScope`s (`assignFixedSlotIndices`,
    `destMod.getTypeContext().unionTy(any, Empty)`, constness, globals,
    `CapturedState`) inside `destMod.getOrCreateDirectBridgeCache()` (pinning
    `fallbackModule` scopes in `table.ownedBridgeScopes`).
  - Wire mixed-module lazy IR routing in `HBC.cpp:194` (entering
    `ScopedTemplateObjectMapSwap` and starting `DirectBatchTransaction` BEFORE
    `generateLazyFunctionIR` whenever `bm.isDirectMode()`, enrolling created IR
    functions via `outCreatedFuncs`). Also wire Task 7's lazy re-parse
    `hasDirectBCUnsupported` recheck directly into per-function IR fallback!
  - Wire standalone fresh `evalMod` for eval-root IR fallback (creating
    `evalMod->getOrCreateDirectDummyTopLevel()`, building bridge inside
    `evalMod->getOrCreateDirectBridgeCache()`, passing `bridgedStoppedVarScope`
    into `generateEvalIR`, and storing `evalMod` in eval
    `BCProviderFromSrc::compilationData_.M`).
  - Remove the final nested-fallback and general `-lazy` gates so DirectBCGen
    handles all untyped JS eagerly and lazily (with lazy re-parse rechecking
    `hasDirectBCUnsupported` and routing directly into per-function IR fallback)!

**Verification & prove-can-fail:**
- Build `hermes`, `hdb`, `APITests`, `HermesBCGenTests` in `/tmp/sh-build-asan`.
- Add `test/BCGen/HBC/Direct/lazy-direct.js` (`RUN: %hermes -Xdirect-hbc -O0 -lazy %s | %FileCheck %s`,
  execution-time oracle covering Direct lazy functions + lazy functions whose
  reparsed body triggers IR fallback!) and `test/BCGen/HBC/Direct/ir-fallback-bridge.js`
  (`RUN: %hermes -Xdirect-hbc -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`
  AND `RUN: %hermes -Xdirect-hbc -O0 -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s`):
  - Direct outer `A` (synthetic `this`, captured `let x`, `const y` TDZ,
    `for (let i)` captured binding, uncaptured `z`) enclosing `async function` /
    `function*` / Phase-1 `class` `G` reading/mutating captures across
    `await`/`yield`.
  - Mixed tagged templates: one Direct site `` tag`a` `` and one IR-fallback
    site `` tag`b` `` inside the SAME `BytecodeModule`, verifying distinct
    template objects (proving shared `externalTemplateIDCounter_` prevents ID 0
    collision!).
- Add a tiny deterministic `#ifndef NDEBUG` test hook
  `hbc::setFailOnFallbackRootIndexForTest(uint32_t rootIdx)` in
  `DirectBCGen.h`/`.cpp` (reset via RAII in tests; fires a deterministic backend
  encoding error when `generateFallbackFunctions` reaches the `rootIdx`-th
  fallback **root** in `tx.reservedFallbackFuncIDs` — NOT raw IR function count,
  since an `async` root includes both an outer wrapper and inner generator
  helper! — asserting before firing that the preceding root `C1`'s detached
  `BytecodeFunction`, `FunctionSourceTable` entry, and raw debug records are
  already staged in `tx`!).
- Add C++ compiler-level rollback & reuse unit test in
  `unittests/BCGen/DirectInfraTest.cpp` (`HermesBCGenTests`, compiler-only):
  - Smart compilation `CompileFlags{lazy = true, debug = true, enableTDZ = true,
    directBCGen = true, preemptiveFileCompilationThreshold = 100,
    preemptiveFunctionCompilationThreshold = 200}` (NOT `-lazy`!).
  - Lazy parent `P` (>200B) queueing two small eager fallback siblings (<200B):
    `C1` (`async` with `"show source"`, fallback root 0) followed by `C2`
    (`async`, fallback root 1), with `setFailOnFallbackRootIndexForTest(1)`
    deterministically failing `C2`'s reserved root ID right after `C1`'s root,
    source entry, and debug records are verified staged in `tx` (capturing
    `C1`'s reserved `funcID`!).
  - **Immediately after `P` fails (BEFORE compiling `P2`/`C3`!)**: snapshot and
    assert `bm.getNumFunctions() == numFuncsBefore`,
    `bm.getFunctionSourceTable().size() == numSourcesBefore`, and
    `bm.getDebugInfo().viewData().size()` / `viewFiles().size()` are unchanged
    (directly catching leaked entries before any subsequent merge!).
  - THEN compile second lazy parent `P2` introducing newly discovered eager
    child `C3` (`"show source"`), asserting `C3`'s `funcID == oldC1FuncID` and
    `FunctionSourceTable` / `DebugInfo` entries reflect `C3`!
- Add runtime + debugger tests in `unittests/API/DebuggerTest.cpp` (`APITests`):
  - End-to-end rollback + reuse execution test using `CompilationMode::SmartCompilation`
    (`API/hermes/hermes.cpp:327`, 64 KiB file / 160 B function thresholds): pad
    the overall script > 64 KiB, pad `P` and `P2` > 160 B (lazy!), keep `C1`
    (`async`, `"show source"`), `C2` (`async`), and `C3` (`"show source"`) each
    < 160 B (eager inside their parents' lazy batches!), trigger
    `setFailOnFallbackRootIndexForTest(1)` on `P` (verify `P` caches its
    compile error), clear the hook, invoke `P2`/`C3`, and assert `C3.toString()`
    returns `C3`'s source and debugger breakpoints resolve to `C3`!
  - Variable inspection & `evalInFrame` inside an IR-fallback `async`/generator
    function nested under Direct ancestors (including `for (let)`).
  - Derived-constructor `evalInFrame` **before `super()`** (TDZ `ReferenceError`
    on `this`, valid `new.target`) and **after `super()`** (valid `this` and
    `new.target`).
  - Standalone eval-root IR fallback: lazy-enabled parent runtime paused inside
    a Direct function with local `let x = 41;` passes a padded (>64 KiB, or
    custom threshold) root-owned class string **directly to
    `Debugger::evalInFrame`**:
    `"class C { m() { return x; } lazyMethod() { /* >200B */ return x + 1; } }; new C()"`
    returning the instance `inst`! Assert `evalProvider->getModule() != nullptr
    && evalProvider->getModule() != parentProvider->getModule()`, verify
    `lazyMethod`'s `CodeBlock` is initially lazy (`isLazy() == true`), invoke
    `inst.lazyMethod()` and assert it returns `42` (proving BOTH the captured-scope
    bridge AND `evalMod` surviving for lazy compile inside that eval!), and
    verify zero ASan errors on teardown!
- Prove-can-fail: break `externalTemplateIDCounter_` (verify Direct+IR template
  ID `0` collision fails), break `assignFixedSlotIndices` (verify slot swap
  corrupts `x` after synthetic `this`), publish `FunctionSourceTable` before
  commit (verify immediate post-failure snapshot fails!); restore and re-run
  green.

---

## Task 9: Full Matrix Verification (`check-hermes`, Test262 Parity, JIT, & Octane Benchmarks)

**Verification steps:**
1. **ASan+Debug+Debugger+MemoryInstrumentation full suite (`/tmp/sh-build-asan`):**
   - Run `LIT_OPTS="-j16" cmake --build /tmp/sh-build-asan --target check-hermes`
     and verify 0 unexpected failures (including `HermesASTTests`,
     `HermesBCGenTests`, `APITests`, `APILeanTests`, and all `Direct/` lit tests).
2. **Test262 parity (`/tmp/sh-build-asan`):**
   - Run `python3 utils/test_runner.py <supported-test262-subset> -b /tmp/sh-build-asan/bin --compile-args ' -Xdirect-hbc'`
     (leading space per `utils/testsuite/cli.py:46`) vs. default `-O0` control
     (without `--opt`), verifying zero regressions on supported ES5/ES6 features.
3. **JIT build verification (`/tmp/sh-build-jit`):**
   - Configure & build with `-DCMAKE_BUILD_TYPE=Release -DHERMESVM_ALLOW_JIT=2`.
   - Run all non-debug `test/BCGen/HBC/Direct/` tests with
     `-Xdirect-hbc -O0 -Xjit=force`, AND run a deterministic JIT provenance
     check on an eager ordinary leaf hot-loop workload: compile once to
     `/tmp/direct-jit.hbc` via `hermesc -Xdirect-hbc -O0 -emit-binary`, verify
     `hbcdump -c 'disassemble;quit' /tmp/direct-jit.hbc` passes
     `CHECK-NOT: Create{{.*}}Environment` on that ordinary leaf function (while confirming the `-O0` IR `.hbc`
     control DOES emit `Create*Environment` and fails that check!), and execute
     that **exact** `/tmp/direct-jit.hbc` with
     `/tmp/sh-build-jit/bin/hermes -b -Xjit=on -Xjit-threshold=1 -Xdump-jitcode=2`
     (`RuntimeFlags.h:213,271`, `JIT.h:25`, `JitCompiler.cpp:712`), matching
     the JIT compile-success status line for that function!
4. **Release build Octane benchmarks (`/tmp/sh-build-release`):**
   - Rebuild `/tmp/sh-build-release` (`hermes`, `hermesc`) and verify across
     the 10 Octane benchmarks (`mandreel`, `typescript`, `pdfjs`, `gbemu`,
     `zlib`, `box2d`, `crypto`, `deltablue`, `raytrace`, `richards`):
     - Exact output parity vs `-O` (for `zlib.js`, pin `Date.now` and compare
       deterministic checksum of decompressed output bytes).
     - Eager compile speedup: `>= 10×` faster than `-O` AND `>= 4×` faster than
       `-O0 -eager` on Mandreel/TypeScript/PDF.js/zlib.
     - Lazy compile speedup: `>= 8×` faster on Mandreel's 146 lazy functions.
     - Pure `.hbc` execution geomean (median of 3 fixed-iteration runs): within
       `1.15×` of `-O`.
5. **Lint & formatting:** Run `arc lint` on all modified/created files and fix
   any new warnings before final review and squash.
