# Direct AST-to-HBC Compiler (Phase 2a: Native ES6 Classes, `super`, & Private Elements) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implement native single-pass Direct AST-to-HBC emission for untyped ES6 classes (`ClassDeclaration`, `ClassExpression`), `super(...)` / `super.prop` / `super[k]` (in classes and object literals), private fields/methods/accessors/brands/`#x in obj`, public/private field initializers, and static blocks — removing classes, `super`, and private names from the per-function IR fallback set while preserving full `DebugInfoSetting::{NONE, THROWING, SOURCE_MAP, ALL}`, lazy compilation, debugger `evalInFrame`, wide-mode (`> 256` regs), and per-function IR fallback bridging for nested `async` / generator methods.

**Architecture:** Extend `lib/BCGen/HBC/DirectBCGen/` with `DirectFuncEmitter-class.cpp`, synthetic function emission (`ImplicitConstructor`, `InstanceElementsInit`, `StaticElementsInit`, `StaticBlock`), a unified per-`DirectFuncKind` AST traversal dispatcher, `DirectScopeTable::privateDecls`, and `Module::DirectBridgeCache::privateEntries` so Direct-compiled classes always materialize their `ClassLikeNode::getScope()` `Environment` (automatically isolating loops, nested classes, and `finally` blocks) and cleanly bridge private fields, brands, and private method/accessor closures into nested IR-fallback `async`/generator methods and debugger `evalInFrame` without mutating shared `SemContext::customData1`. No HBC format or opcode changes.

**Tech Stack:** C++17 (no exceptions/RTTI, 80-col, 2-space indent, MIT headers, doc comments on all declarations), Sapling (`sl`), CMake + Ninja + Clang (`/usr/local/bin/clang.par`, `/usr/local/bin/clang++.par`), GoogleTest, `hermes-lit` (`-j16`).

**Spec reference:** `doc/superpowers/specs/2026-12-16-direct-ast-to-hbc-design.md` (§Phase 2: Native ES6 classes; §Optional debugging support; §Per-function IR fallback and captured-scope bridge).

**Follow-up out of scope for this plan:** Syntactic `.call`/`.apply` (`JmpBuiltinIs`) and `Math.imul` fast paths (Phase 2b) and default enablement (Phase 3).

---

## Global Build, Test & Hygiene Constraints

1. **Out-of-tree builds only** (never inside EdenFS):
   - ASan + Debug + Debugger + MemoryInstrumentation: `/tmp/sh-build-asan` (already configured with `-G Ninja -DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS="-O1" -DCMAKE_C_FLAGS="-O1" -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DCMAKE_C_COMPILER=/usr/local/bin/clang.par -DCMAKE_CXX_COMPILER=/usr/local/bin/clang++.par -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`).
   - Release + Debugger + JIT: `/tmp/sh-build-release` (already configured with `-DCMAKE_BUILD_TYPE=Release -DHERMES_ENABLE_DEBUGGER=ON -DHERMESVM_ALLOW_JIT=2`).
2. **Parallelism caps:** Compile with `-- -j12` (32 GiB FaaS container). Run `hermes-lit` directly with `-j16` (never `check-hermes` without `-j16` on a 174-core container, which can OOM under ASan).
3. **Lean VM header & link isolation:** `include/hermes/BCGen/HBC/Bytecode.h`, `DebugInfo.{h,cpp}`, `BCProvider.cpp`, and `HBCStub.cpp` MUST NOT include `hermes/IR/IR.h` or depend on `hermesIR`/`hermesSema`. Verify `APILeanTests` builds & passes.
4. **GC safety:** No runtime VM (`lib/VM/`) edits are expected; if any `lib/VM/` or `API/hermes/` file is touched, follow `/gc-safe-coding`.
5. **Prove-can-fail rule:** Every task verifies that its new tests fail when the corresponding implementation change is temporarily broken, then restores, rebuilds, and re-runs green.
6. **Lint & formatting:** Run `arc lint` clean on all modified files before committing (`sl commit` runs `arc f` hook).

---

## Task 1: Sema `usesSuper`, `DirectScopeTable` Private Metadata, `DirectBridgeCache` Private Bridging, `ESTreeIRGen`/Lazy Fixes, & Missing Opcode Wrappers

**Files:**
- Modify: `include/hermes/Sema/SemContext.h`
- Modify: `lib/Sema/SemContext.cpp`
- Modify: `lib/Sema/SemanticResolver.cpp`
- Modify: `include/hermes/BCGen/HBC/DirectMeta.h`
- Modify: `include/hermes/IR/IR.h`
- Modify: `lib/IR/IR.cpp`
- Modify: `lib/IRGen/ESTreeIRGen.h`
- Modify: `lib/IRGen/ESTreeIRGen.cpp`
- Modify: `lib/IRGen/ESTreeIRGen-func.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `unittests/AST/ResolverTest.cpp`
- Modify: `unittests/BCGen/DirectInfraTest.cpp`

*(Note: Keep `hasDirectBCUnsupported = true` on `ClassDeclaration`, `ClassExpression`, `PrivateName`, and `Super` in `SemanticResolver.cpp` until Task 4 so untyped classes stay safely on IR until all of Tasks 1–3 are complete.)*

- [ ] **Step 1.1: Add `FunctionInfo::usesSuper` in Sema**
  - In `include/hermes/Sema/SemContext.h`: add `bool usesSuper : 1;` (initialized to `false`, copied in `FunctionInfo`'s cloning constructor in `lib/Sema/SemContext.cpp`).
  - In `lib/Sema/SemanticResolver.cpp::visit(ESTree::SuperNode *, ESTree::Node *)`: set `curFunctionInfo()->usesSuper = true;` (in addition to `usesThis = true`).
  - Note: an arrow inside an object method (`const o = { m() { return () => super.x; } };`) already sets `m->containsArrowFunctions == true`, which `objectNeedsHomeObject` already checks; adding `fnInfo->usesSuper` to `objectNeedsHomeObject` handles direct `super.x` inside `m()` without arrows once `super` no longer sets `hasDirectBCUnsupported`.

- [ ] **Step 1.2: Add `DirectPrivateSlotInfo` to `DirectScopeTable` & rollback cleanup**
  - In `include/hermes/BCGen/HBC/DirectMeta.h`:
    - Add POD struct:
      ```cpp
      /// Environment slot descriptors for a private method, getter, setter, or
      /// getter/setter pair owned by a Direct-compiled class scope.
      /// For PrivateMethod, PrivateGetter, and standalone PrivateSetter, the
      /// closure lives in `funcOrGetterSlot` (matching IRGen's
      /// SingleFunctionEntry::functionObject). For PrivateGetterSetter, the
      /// getter lives in `funcOrGetterSlot` and the setter in `setterSlot`.
      struct DirectPrivateSlotInfo {
        EnvSlotRef brandSlot{};
        EnvSlotRef funcOrGetterSlot{};
        EnvSlotRef setterSlot{};
      };
      ```
    - Add member on `DirectScopeTable`:
      `llvh::DenseMap<std::pair<DirectScopeID, const sema::Decl *>, DirectPrivateSlotInfo> privateDecls{};`
  - In `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp::rollbackScopeTableEntries`: erase any entry in `table.privateDecls` whose `key.first > scopesBefore` (using the same cleanup pattern as `declSlots`).

- [ ] **Step 1.3: Add `BridgedPrivateEntry` to `Module::DirectBridgeCache` & wire `ESTreeIRGen::getDeclDataPrivate`**
  - In `include/hermes/IR/IR.h`:
    - Add POD struct inside namespace-level `struct DirectBridgeCache`:
      ```cpp
      /// Bridged IR Variables for a private method/accessor owned by a
      /// Direct-compiled class scope.
      /// Standalone PrivateMethod, PrivateGetter, and PrivateSetter store
      /// their closure in `funcOrGetter`; PrivateGetterSetter populates both
      /// `funcOrGetter` (getter) and `setter`.
      struct BridgedPrivateEntry {
        Variable *classBrand{nullptr};
        Variable *funcOrGetter{nullptr};
        Variable *setter{nullptr};
      };
      ```
    - Add `llvh::DenseMap<VariableScope *, llvh::DenseMap<const sema::Decl *, BridgedPrivateEntry>> privateEntries{};` on `DirectBridgeCache`.
    - In `DirectBridgeCache::eraseBridgedScope(const void *scopeTable, uint32_t scopeID, VariableScope *vs)` (`lib/IR/IR.cpp:832`): also `privateEntries.erase(vs)`.
    - Add `const DirectBridgeCache::BridgedPrivateEntry *Module::lookupBridgedPrivate(VariableScope *fromScope, const sema::Decl *decl) const` walking `fromScope` up via `getParentScope()` and probing `privateEntries[vs].find(decl)`.
  - In `lib/IRGen/ESTreeIRGen.h`:
    - Add member `PrivateNameFunctionTable bridgedPrivateTable_{};` and `llvh::DenseMap<const sema::Decl *, PrivateNameFunctionTable::BaseEntry *> bridgedPrivateLookup_{};` on `ESTreeIRGen` (ephemeral per-`ESTreeIRGen` instance — NEVER mutates shared `SemContext::customData1`, eliminating any dangling pointer risk for transient `evalMod`s!).
    - Make `getDeclDataPrivate<T>(sema::Decl *decl)` a **non-static** member method:
      1. If `Mod->getDirectBridgeCache()`: check `bridgedPrivateLookup_.find(decl)`; if missing, call `Mod->lookupBridgedPrivate(curBridgeParentVarScope_, decl)`. If found, materialize either a `SingleFunctionEntry(entry->classBrand, entry->funcOrGetter)` (for `PrivateMethod`, `PrivateGetter`, and standalone `PrivateSetter` — all three normalized into `funcOrGetterSlot`!) or `GetterSetterEntry(entry->classBrand, entry->funcOrGetter, entry->setter)` (for `PrivateGetterSetter`) inside `bridgedPrivateTable_`, cache in `bridgedPrivateLookup_[decl]`, and return `static_cast<T *>(ptr)`.
      2. Otherwise fall through to `assert(decl->customData); return static_cast<T *>(decl->customData);`.
  - In `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp::buildDirectIRBridge`:
    - When populating hidden slots (`i >= entry->numVisibleSlots`), if `slotDecl && sema::Decl::isKindPrivateName(slotDecl->kind)` (i.e. `PrivateField`), set `var->setType(Type::createPrivateName())` and insert `{slotDecl, var}` into `cache.declMaps[vs]`.
    - For `thisSlot` when bridging a derived constructor's `?CHECKED_this` (or when `thisSlot` belongs to a `ScopeEntry` whose `FunctionInfo` has `constructorKind == Derived`), preserve `destMod.getTypeContext().unionTy(Type::createObject(), Type::createEmpty())` so IR passes (`InstSimplify`, `Lowering`) never fold away `ThrowIfInst` checks on bridged `?CHECKED_this`!
    - After materializing `vs` for `(entryTable, entry->id)` and its ancestors, scan `entryTable->privateDecls` for entries matching `key.first == entry->id` and populate `cache.privateEntries[vs][decl]` by resolving `info.brandSlot`, `info.funcOrGetterSlot`, and `info.setterSlot` via `resolveDirectSlotToBridgedVar` (marking each resolved brand `Variable` as `Type::createPrivateName()` and each closure `Variable` as `Type::createObject()`).

- [ ] **Step 1.4: Fix base-constructor debugger capture (`ESTreeIRGen-func.cpp` & `DirectFuncEmitter.cpp`), `doDirectFallbackFunction` constructor kind, & `getDirectLazyFunctionKind`**
  - **Base & derived constructor debugger `this`/`new.target` persistence (P1):**
    - `Debugger.cpp:1337-1343` explicitly passes `undefined` as `new.target` (and original frame receiver) for ALL `JSClass` constructors (both `Base` and `Derived`), expecting the eval function to run as an arrow reading captured `this` and `new.target`.
    - In `lib/IRGen/ESTreeIRGen-func.cpp:1580-1583`: change `isNestedInDerivedCons` (`== ConstructorKind::Derived`) to `isNestedInClassCons` (`!= ConstructorKind::None`) so BOTH base and derived constructors persist `capturedState.thisVal` and `capturedState.newTarget` in `EvalCompilationDataInst` under `DebugInfoSetting::ALL`! (Verify `ESTreeIRGen-func.cpp:736-739` already allocates `newTarget` for `isLegacyClassConstructor` under `ALL`.)
    - In `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp:501-505`: apply the exact same check (`nearestNonArrow(semInfo_)->constructorKind != ConstructorKind::None`) so Direct base and derived constructors both persist `thisSlot` and `newTargetSlot` in `CompiledEval` under `DebugInfoSetting::ALL`.
  - In `lib/IRGen/ESTreeIRGen.cpp::doDirectFallbackFunction`: check `node->getSemInfo()->constructorKind` BEFORE `node->isMethodDefinition`:
    - `ConstructorKind::Base` → `Function::DefinitionKind::ES6BaseConstructor`
    - `ConstructorKind::Derived` → `Function::DefinitionKind::ES6DerivedConstructor`
    - Else `node->isMethodDefinition` → `Function::DefinitionKind::ES6Method`, else `ES5Function`.
  - In `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp::getDirectLazyFunctionKind`: accept `const ESTree::Node *parentNode`; if `llvh::isa_and_nonnull<ESTree::MethodDefinitionNode>(parentNode)` return `ESTree::NodeKind::MethodDefinition`; else if `fn->isMethodDefinition` return `ESTree::NodeKind::Property`; else return `fn->getKind()`. Update its actual caller in `buildLazyStubFunction` (`DirectFuncEmitter.cpp:415`), passing `pending.parentNode`.

- [ ] **Step 1.5: Add wide-safe HBC opcode wrappers to `DirectFuncEmitter.{h,cpp}`**
  - Verify each operand role against `include/hermes/BCGen/HBC/BytecodeList.def`, `lib/VM/Interpreter.cpp`, and `lib/VM/Interpreter-slowpaths.cpp`:
    - `uint8_t acquirePrivateNameCacheIdx()` (returns `nextPrivateNameCacheIdx_++` while `< 255`, else `255` = `PRIVATE_NAME_CACHE_DISABLED`, matching `acquireReadCacheIdx()`).
    - `emitCreateBaseClass(uint32_t clsOut, uint32_t homeObjOut, uint32_t envReg, uint32_t funcID)`: 2 write-only `Out` (`shortOut(clsOut)`, `shortOut(homeObjOut)`) + 1 `In` (`shortIn(envReg)`), emits `CreateBaseClass` if `funcID <= UINT16_MAX` else `CreateBaseClassLongIndex`, `canThrow = true`, flushes `homeObjOut` then `clsOut` last.
    - `emitCreateDerivedClass(uint32_t clsOut, uint32_t homeObjOut, uint32_t envReg, uint32_t superClsReg, uint32_t funcID)`: 2 write-only `Out` + 2 `In` (4 scratch regs max, fits in `r0..r4`!), emits `CreateDerivedClass` if `funcID <= UINT16_MAX` else `CreateDerivedClassLongIndex`, `canThrow = true`.
    - `emitCreatePrivateName(uint32_t dst, uint32_t descStrID)`: `shortOut(dst)`, `canThrow = true`.
    - `emitAddOwnPrivateBySym(uint32_t obj, uint32_t val, uint32_t sym)`: 3 `shortIn`, `canThrow = true`.
    - `emitGetOwnPrivateBySym(uint32_t dst, uint32_t obj, uint32_t sym)`: `shortOut(dst)` + 2 `shortIn`, `acquirePrivateNameCacheIdx()`, `canThrow = true, forceValid = true`.
    - `emitPutOwnPrivateBySym(uint32_t obj, uint32_t val, uint32_t sym)`: 3 `shortIn`, `acquirePrivateNameCacheIdx()`, `canThrow = true, forceValid = true`.
    - `emitPrivateIsIn(uint32_t dst, uint32_t sym, uint32_t obj)`: `shortOut(dst)` + 2 `shortIn`, `acquirePrivateNameCacheIdx()`, `canThrow = true, forceValid = true`.
    - `emitLoadParentNoTraps(uint32_t dst, uint32_t obj)`: `shortOut(dst)` + `shortIn(obj)`, `canThrow = false`.
    - `emitGetByIdWithReceiverLong(uint32_t dst, uint32_t obj, uint32_t receiver, uint32_t strID)`: `shortOut(dst)` + 2 `shortIn`, `acquireReadCacheIdx()`, `canThrow = true, forceValid = true`.
    - `emitGetByValWithReceiver(uint32_t dst, uint32_t obj, uint32_t prop, uint32_t receiver)`: `shortOut(dst)` + 3 `shortIn` (4 scratch regs max, fits in `r0..r4`!), `canThrow = true, forceValid = true`.
    - `emitPutByValWithReceiver(uint32_t obj, uint32_t prop, uint32_t val, uint32_t receiver, bool isStrict)`: 4 `shortIn` (fits in `r0..r4`!), `canThrow = true, forceValid = true`.
    - `emitCreateThisForSuper(uint32_t dst, uint32_t closure, uint32_t newTarget)`: `shortOut(dst)` + 2 `shortIn`, `acquireReadCacheIdx()`, `bm_.addEmptyObjectShape()` (matching `ISel.cpp:2234-2257`!), `canThrow = true, forceValid = true`.
    - `emitCallWithNewTarget(uint32_t dst, uint32_t callee, uint32_t newTarget, uint32_t argCount)` (P8): updates `maxCallArgs_`. When `argCount <= UINT8_MAX`, emits `CallWithNewTarget(shortOut(dst), shortIn(callee), shortIn(newTarget), static_cast<uint8_t>(argCount))` (3 scratch regs max). When `argCount > UINT8_MAX`, materializes `argCount` into a fresh temp register `argCountReg` via `emitLoadConstNumber` (before acquiring scratch regs!), invokes `CallWithNewTargetLong(shortOut(dst), shortIn(callee), shortIn(newTarget), shortIn(argCountReg))` (4 scratch regs max, fits in `r0..r4`!), and frees `argCountReg`! Both paths record `canThrow = true, forceValid = true`.
    - `emitThrowIfThisInitialized(uint32_t checkedThis)`: `shortIn(checkedThis)`, `canThrow = true, forceValid = true`.
    - `emitTypeOfIs(uint32_t dst, uint32_t val, TypeOfIsTypes types)`: `shortOut(dst)` + `shortIn(val)`, `canThrow = false`.
    - `emitThrowTypeError(llvh::StringRef msg)` & `emitThrowReferenceError(llvh::StringRef msg)` helpers emitting `CallBuiltin(HermesBuiltin_throwTypeError / HermesBuiltin_throwReferenceError, LoadConstString(msg))` cleanly!

- [ ] **Step 1.6: Unit tests, prove-can-fail, lint & commit**
  - Add Sema test in `unittests/AST/ResolverTest.cpp` verifying `FunctionInfo::usesSuper` is `true` on object/class methods using `super` and `false` on methods using only `this`.
  - Add unit tests in `unittests/BCGen/DirectInfraTest.cpp` verifying:
    - `DirectScopeTable::privateDecls` rollback erases entries with `id > scopesBefore` while preserving older entries.
    - `Module::DirectBridgeCache::privateEntries` lookup along parent `VariableScope` chain (for `PrivateMethod`, `PrivateGetter`, standalone `PrivateSetter` in `funcOrGetter`, and `PrivateGetterSetter`) and automatic erasure in `eraseBridgedScope(vs)`.
  - **Prove-can-fail:** temporarily omit `privateEntries.erase(vs)` in `eraseBridgedScope` → verify `DirectInfraTest` fails; restore and re-run green.
  - Build `HermesASTTests HermesBCGenTests APILeanTests APITests hermes hermesc` in `/tmp/sh-build-asan -- -j12`; run `HermesASTTests`, `HermesBCGenTests`, `APILeanTests`, and `APITests --gtest_filter='*Debugger*'` green; verify `arc lint` clean; `sl commit`.

---

## Task 2: Synthetic Functions, Unified Traversal Dispatcher, Base/Derived Constructors, `this` TDZ, `super()`, `super.prop`, & Object-Literal `super`

**Files:**
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`

- [ ] **Step 2.1: Generalize `DirectPendingFunc`, `DirectModuleContext::classMetas`, & unified `visitCurrentFuncExecutableAST` dispatcher (P5)**
  - Add `enum class DirectFuncKind : uint8_t { Regular, ImplicitConstructor, InstanceElementsInit, StaticElementsInit, StaticBlock };` on `DirectPendingFunc`.
  - Add fields on `DirectPendingFunc`:
    - `DirectFuncKind kind{DirectFuncKind::Regular};`
    - `ESTree::ClassLikeNode *classNode{nullptr};` (for `ImplicitConstructor`, `InstanceElementsInit`, `StaticElementsInit`)
    - `ESTree::StaticBlockNode *staticBlockNode{nullptr};` (for `StaticBlock`)
    - `sema::FunctionInfo *syntheticSemInfo{nullptr};`
    - `const DirectClassMeta *classMeta{nullptr};` (stable pointer into `DirectModuleContext::classMetas` `std::deque<DirectClassMeta>` so pointers outlive the enclosing `DirectFuncEmitter` for all queued synthetic children and across normal→wide retries!)
    - `Identifier syntheticName{};` (for `<instance_members_initializer:C>`, `<static_elements_initializer:C>`, `<C:static_block_0>`, implicit ctor name `C` / `""`).
  - Key `compiledChildIDs_` on `std::pair<const void *, uint8_t>` (`{astNode, static_cast<uint8_t>(kind)}`) so `ImplicitConstructor`, `InstanceElementsInit`, `StaticElementsInit`, `StaticBlock`, and `Regular` functions on the same `ClassLikeNode` never collide and reuse exact `funcID`s on normal→wide retry or `finally` duplication!
  - **Unified per-`DirectFuncKind` AST traversal dispatcher (P5):**
    - Add a single templated helper `visitCurrentFuncExecutableAST(Visitor &v)` (used by **ALL** prepass collectors: class discovery, loop discovery, scope discovery, and home-object discovery!) with strict boundary stops (`FunctionLikeNode`, `StaticBlockNode`, and `ClassPropertyNode::_value` / `ClassPrivatePropertyNode::_value` on any visited `ClassLikeNode`!):
      - `DirectFuncKind::Regular`: visits `funcNode_` params & body (skipping nested `FunctionLikeNode`, `StaticBlockNode`, and nested `ClassPropertyNode::_value`/`ClassPrivatePropertyNode::_value`, while still visiting `ClassLikeNode::_superClass` and computed keys!).
      - `DirectFuncKind::ImplicitConstructor`: visits nothing (no user AST).
      - `DirectFuncKind::InstanceElementsInit`: iterates `classNode->_body->_body` and visits ONLY `_value` of non-static `ClassPropertyNode` and non-static `ClassPrivatePropertyNode` (with the same nested function/static-block/nested-class-field-value stops, so `class A { x = class B { #y = 1; }; }` discovers `B` cleanly inside `A`'s `InstanceElementsInit`!).
      - `DirectFuncKind::StaticElementsInit`: iterates `classNode->_body->_body` and visits ONLY `_value` of static `ClassPropertyNode` and static `ClassPrivatePropertyNode` (with the same nested stops).
      - `DirectFuncKind::StaticBlock`: iterates `staticBlockNode->_body` statements (with the same nested stops).
  - Ensure `DirectFuncEmitter` helpers (`getFuncSemInfo()`, `getFuncSourceRange()`, `computeDirectProhibitInvoke()`, `countExpectedParamsIncludingThis()`, `emitFunctionBody()`) dispatch cleanly on `pending_.kind`:
    - `ImplicitConstructor`: `ProhibitInvoke::Call`, `ParamCount = 1`, `StrictMode = true`, `FunctionName = syntheticName`.
    - `InstanceElementsInit` / `StaticElementsInit` / `StaticBlock`: `ProhibitInvoke::None`, `ParamCount = 1`, `StrictMode = true`.

- [ ] **Step 2.2: Base & derived constructor prologues, `this` TDZ, & constructor returns**
  - **Root env & `thisSlot` in `prepassEnvScopes()`:**
    - For `ConstructorKind::Base`: ALWAYS materialize root env and allocate hidden `thisSlot` (matching `ESTreeIRGen-func.cpp:452-458`); also allocate `newTargetSlot` if `containsArrowFunctions || debugMode_` (so base-ctor debugger `evalInFrame("this")` & `evalInFrame("new.target")` work per P1!).
    - For `ConstructorKind::Derived`: ALWAYS materialize root env and allocate hidden `thisSlot` (`?CHECKED_this`); also allocate `newTargetSlot` if `containsArrowFunctions || debugMode_`.
    - Under `DebugInfoSetting::ALL`: persist `clsConstructorSlot`, `clsInstElemInitSlot`, `homeObjectSlot` in `CompiledEval`; persist `thisSlot` & `newTargetSlot` iff `isArrowLike_ || nearestNonArrow(semInfo_)->constructorKind != ConstructorKind::None` (P1 — covers both Base and Derived constructors!).
  - **Prologue emission (`emitPrologue()`):**
    - `ConstructorKind::Base` (explicit & implicit):
      1. `ntReg = emitGetNewTarget`
      2. `protoReg = emitGetById(ntReg, "prototype")`
      3. `thisObj = emitNewObjectWithParent(protoReg, /* shapeIdx */ 0)`
      4. Store `thisObj` into `thisSlot` in root env.
      5. If `curCapturedState_.clsInstElemInitSlot.isValid()`: emit `emitCallInstanceElementsInit(thisObj)` (loads closure from `clsInstElemInitSlot`, calls `Call1(fn, thisObj)`).
    - `ConstructorKind::Derived` (explicit):
      1. Initialize `thisSlot` to `Empty` (`LoadConstEmpty` + `StoreToEnvironment`) **BEFORE** emitting parameter default initializers and body declarations (so `constructor(x = this) {}` triggers TDZ and `constructor(x = super()) {}` works!).
    - `DirectFuncKind::ImplicitConstructor` with `ConstructorKind::Derived`:
      1. Initialize `thisSlot` to `Empty`.
      2. `callee = emitLoadParentNoTraps(load(clsConstructorSlot))`; `nt = emitGetNewTarget()`; `createdThis = emitCreateThisForSuper(callee, nt)`.
      3. Call `HermesBuiltin_applyArguments(callee, createdThis, nt)` (matching `ESTreeIRGen-legacy-class.cpp:926`).
      4. Store result into `thisSlot`.
      5. If `curCapturedState_.clsInstElemInitSlot.isValid()`: call `instElemInitFunc` with `this = result`.
      6. Return `result`.
  - **`genThisExpr(uint32_t dstReg)`:**
    - If `semCtx_.nearestNonArrow(semInfo_)->constructorKind == ConstructorKind::Derived` (covering explicit derived ctor, arrows inside it, AND arrow-shaped `evalInFrame` inside it!): load `thisSlot` into a fresh temp `tmp`, emit `emitThrowIfEmpty(dst, tmp)` (preserving `C1` user-local dst safety!), free `tmp`.
    - Else if `semInfo_->constructorKind == ConstructorKind::Base` (or arrow / arrow-shaped eval inside a base constructor with valid `thisSlot`): load `thisSlot` directly into `dst` (no `ThrowIfEmpty` needed; base ctor initializes `thisSlot` before body!).
    - Otherwise existing `this` handling unchanged.
  - **Constructor `ReturnStatement` & `emitEpilogue()`:**
    - Extract helper `emitConstructorReturn(ExprVal retVal, bool isImplicitEpilogue, bool isReturningThis)`:
      - `Base`: if `isImplicitEpilogue` or `retVal` is `Const(Undefined)` → return `load(thisSlot)`; if `isReturningThis` → return `retVal`; else `emitSelectObject(res, load(thisSlot), retVal)` and `emitRet(res)`!
      - `Derived`: if `isImplicitEpilogue` or `retVal` is `Const(Undefined)` → return `emitThrowIfEmpty(load(thisSlot))`; if `isReturningThis` → return `retVal` (already checked by `genThisExpr`!); else:
        1. `JmpTypeOfIs retObjLabel, retReg, Object | Function`
        2. `JStrictEqualLong retUndefLabel, retReg, undefined`
        3. `emitThrowTypeError("Derived constructors may only return an object or undefined.")`
        4. `retUndefLabel`: `checkedThis = emitThrowIfEmpty(load(thisSlot))`; `emitRet(checkedThis)`
        5. `retObjLabel`: `emitRet(retReg)`.
      - **CRITICAL:** Remember `SurroundingTry` unwinding! For `return expr;` inside a `try/finally` in a base/derived constructor, evaluate `expr` into a snapshot temp BEFORE running `finally` blocks, run `finally` blocks, and THEN run `emitConstructorReturn(snapshot)` at the transfer site (matching `ESTreeIRGen-stmt.cpp:1197-1205`)!

- [ ] **Step 2.3: `super(...)`, `super.prop` / `super[k]`, & object-literal `super`**
  - **`genSuperCallExpr(ESTree::CallExpressionNode *call, uint32_t dstReg)`** (dispatched from `genCallExpr` when `llvh::isa<ESTree::SuperNode>(call->_callee)`):
    1. `ntReg = genNewTargetExpr()` (in owned temp).
    2. `ctorReg = load(curCapturedState_.clsConstructorSlot)`; `calleeReg = emitLoadParentNoTraps(ctorReg)`.
    3. **Evaluate arguments BEFORE `CreateThisForSuper`** (ES spec 13.3.7.1!):
       - Spread args: build `argsArr` via `genArrayFromNodeList`, `createdThis = emitCreateThisForSuper(calleeReg, ntReg)`, `superRes = CallBuiltin(HermesBuiltin_applyWithNewTarget, {calleeReg, argsArr, createdThis, ntReg})`.
       - Non-spread args: evaluate all explicit args into owned temps, `createdThis = emitCreateThisForSuper(calleeReg, ntReg)`, emit outgoing `MovLong`s (`arg[0] = createdThis`, `arg[1..N] = explicit args`) + `emitCallWithNewTarget(callRes, calleeReg, ntReg, N + 1)` (uses `CallWithNewTarget` for `<= 255` and materialized-`argCountReg` `CallWithNewTargetLong` for `> 255` per P8!), `superRes = emitSelectObject(createdThis, callRes)`.
    4. Load `curThis = load(thisSlot)` (pointing to derived ctor's `?CHECKED_this`), emit `emitThrowIfThisInitialized(curThis)`.
    5. Store `superRes` into `thisSlot`.
    6. If `curCapturedState_.clsInstElemInitSlot.isValid()`: call `instElemInitFunc` with `this = superRes`.
    7. Return `superRes` (into `dstReg` respecting `isUserLocalReg`!).
  - **`super.prop` & `super[k]` (`genMemberExpr`, `createLRef`, `loadLRef`, `storeLRef`, `genCallExpr`, `genUnaryExpr` `delete`):**
    - Add `DirectLRef::Kind::SuperPropById` and `DirectLRef::Kind::SuperPropByVal` carrying `{objReg (superObj), thisReg (thisVal), propName / propReg}`.
    - Load (`genMemberExpr` when `llvh::isa<ESTree::SuperNode>(mem->_object)`):
      1. `thisVal = genThisExpr()` FIRST (triggers derived-ctor `this` TDZ, matching `ESTreeIRGen-expr.cpp:1221-1228`), then `superObj = emitLoadParentNoTraps(load(homeObjectSlot))`, then computed property key (if computed).
      2. Non-computed: `emitGetByIdWithReceiverLong(res, superObj, thisVal, strID)`.
      3. Computed: `emitGetByValWithReceiver(res, superObj, propReg, thisVal)`.
    - Call (`super.m(args)` / `super[k](args)` in `genCallExpr`): evaluate `super` member passing `thisVal` as `thisReg` to the call (protecting `thisVal` against argument mutation!).
    - Store / compound / update (`createLRef` / `loadLRef` / `storeLRef` for `super.x = v`, `super[k] += 1`, `++super.x`):
      - `createLRef`: `thisVal = genThisExpr()`, `superObj = emitLoadParentNoTraps(load(homeObjectSlot))`, for computed key apply `C2`'s `JmpTypeOfIs` `Object|Function` `ToPropertyKey` guard!
      - `loadLRef`: `emitGetByIdWithReceiverLong` / `emitGetByValWithReceiver` with `thisVal` as receiver!
      - `storeLRef`: `emitPutByValWithReceiver(superObj, keyReg, valReg, thisVal, isStrict)` (materializing non-computed string key via `LoadConstString` into a temp reg!).
    - `delete super.x` / `delete super[k]` (`genUnaryExpr` under `-test262`): evaluate computed key if computed (per ES spec / `ESTreeIRGen-expr.cpp:1192-1200`), then `emitThrowReferenceError("Cannot delete a super property.")`!
  - **Object-literal `super`:**
    - Update `objectNeedsHomeObject` (`DirectFuncEmitter.cpp:176-202`) to ALSO return `true` when `fnInfo && fnInfo->usesSuper`!
  - Build `/tmp/sh-build-asan -- -j12`, run `HermesBCGenTests` + `APITests --gtest_filter='*Direct*'` + `test/BCGen/HBC/Direct/` green, verify `arc lint` clean, `sl commit`.

---

## Task 3: Native `ClassDeclaration` / `ClassExpression`, Private Elements, Field Initializers, & Static Blocks (`DirectFuncEmitter-class.cpp`)

**Files:**
- Create: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-class.cpp`
- Modify: `lib/BCGen/HBC/CMakeLists.txt` (register `DirectBCGen/DirectFuncEmitter-class.cpp` in `hermesHBCBackend`)
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`

- [ ] **Step 3.1: `DirectClassMeta` & class pre-pass ownership integration in `prepassEnvScopes()` (P4)**
  - Define `DirectClassMeta` (owned by `DirectModuleContext::classMetas` `std::deque<DirectClassMeta>` so pointers stay valid for all queued synthetic functions and across normal→wide retries):
    - `DirectScopeID classScopeID{0};`
    - `EnvSlotRef classVarSlot{};`
    - `EnvSlotRef prototypeVarSlot{};`
    - `EnvSlotRef instElemInitFuncSlot{};`
    - `EnvSlotRef instanceBrandSlot{};`
    - `EnvSlotRef staticBrandSlot{};`
    - `bool hasInstancePrivateMethod{false};`
    - `bool hasStaticPrivateMethod{false};`
    - `llvh::DenseMap<const ESTree::ClassPropertyNode *, EnvSlotRef> computedKeySlots{};`
    - `llvh::DenseMap<const sema::Decl *, DirectPrivateSlotInfo> privateMethodSlots{};`
    - `llvh::DenseMap<const sema::Decl *, EnvSlotRef> privateFieldSlots{};`
    - `llvh::SmallVector<const sema::Decl *, 4> orderedPrivateFields{};` (source declaration order for `CreatePrivateName`)
    - `const sema::Decl *classExprNameDecl{nullptr};`
  - **Integrate class-scope ownership BEFORE generic root/loop allocation (P4):**
    - Run class discovery via `visitCurrentFuncExecutableAST` BEFORE root/loop decl allocation and `assignFixedRegisters()`:
      1. Mark every `classNode->getScope()` as owned by `classNode` in `classOwnedScopes_` (and mark its scope claimed in `scopeOwner_` so NEITHER `LoopDiscoveryVisitor` NOR `prepassEnvScopes`'s root/unclaimed-scope loop NOR `assignFixedRegisters()` ever duplicates `ClassExprName` or any `Private*` decl into `S_root`, a loop env, or a fixed local register!).
      2. Determine each `classNode`'s enclosing materialized `DirectScopeID` (properly nesting under `for`/`while` iteration envs, enclosing `ClassLikeNode` scopes — e.g. `class A extends (class B {}) {}` or `class A { [class B {}]() {} }` — or `S_root`!).
      3. Allocate ONE `DirectScopeTable::ScopeEntry` for `classNode->getScope()` (reusing the exact same `classScopeID` and `DirectClassMeta` across normal→wide retries without leaking duplicate `ScopeEntry` rows!):
         - `numVisibleSlots = 0` (`shouldListDecl` excludes `ClassExprName` and `Private*`, so debugger `getVariableCounts` stays exact).
         - Hidden suffix slots (`>= numVisibleSlots`, using **`{classEntry.envDepth, slot}`** for every `EnvSlotRef` — NEVER `{classScopeID, slot}`, since `EnvSlotRef::envDepth` is the lexical environment depth while `classScopeID` is the global `DirectScopeTable` row ID! — and recording persistent `DeclStorage` mappings in **`envDeclStorage_`** [matching `DirectFuncEmitter.cpp:1294`] so `assignFixedRegisters()` preserves them across both the initial attempt and normal→wide retries!):
           - Optional `ClassExprName` decl slot (`slotDecls[slot] = classExprNameDecl`, recorded in `scopeTable->declSlots[{classScopeID, classExprNameDecl}] = slot` AND appended via `envDeclStorage_.emplace_back(classExprNameDecl, DeclStorage{Kind::EnvSlot, classEntry.envDepth, slot, classScopeID})` [matching `DirectFuncEmitter.cpp:1294`] so `assignFixedRegisters()` repopulates `declStorage_[classExprNameDecl]` on every attempt and same-function reads/writes inside `extends` and computed keys resolve straight to `classScope`'s active `Environment` slot via `activeEnvs_`!)
           - `classVarSlot = {classEntry.envDepth, slot}`, `prototypeVarSlot = {classEntry.envDepth, slot}`, optional `instElemInitFuncSlot = {classEntry.envDepth, slot}` (iff `classNode->instanceElementsInitFunctionInfo != nullptr`)
           - Every `PrivateField` decl in `slotDecls[slot] = decl`, `scopeTable->declSlots[{classScopeID, decl}] = slot`, `classMeta.privateFieldSlots[decl] = {classEntry.envDepth, slot}`, AND appended via `envDeclStorage_.emplace_back(decl, DeclStorage{Kind::EnvSlot, classEntry.envDepth, slot, classScopeID})` (for same-function `#x` inside computed keys across both initial and wide-retry attempts!).
           - Optional `instanceBrandSlot = {classEntry.envDepth, slot}` / `staticBrandSlot = {classEntry.envDepth, slot}`.
           - Per-private-method/accessor closure slots (all `EnvSlotRef`s carrying `{classEntry.envDepth, slot}`): **standalone `PrivateMethod`, `PrivateGetter`, AND standalone `PrivateSetter` all store their closure in `funcOrGetterSlot` (P2!)**; `PrivateGetterSetter` stores getter in `funcOrGetterSlot` and setter in `setterSlot`. Record `DirectPrivateSlotInfo` in BOTH `classMeta.privateMethodSlots[decl]` AND `scopeTable->privateDecls[{classScopeID, decl}]`!
           - Per-computed-`ClassPropertyNode` key slot (`classMeta.computedKeySlots[prop] = {classEntry.envDepth, slot}`).
      4. Ensure `emitDeclLoad` / `emitDeclStore` / `resolveActiveEnvForScope(DirectScopeID)` cleanly locates any currently active `classScopeID` on `activeEnvs_` (handling nested classes `class A extends (class B {}) {}`, multiple sibling classes at the same depth, and same-function reads of `ClassExprName` in heritage/computed keys!) while keeping `lookupOuterDecl` for enclosing function ancestors!

- [ ] **Step 3.2: Emit `ClassDeclaration` / `ClassExpression` in `DirectFuncEmitter-class.cpp` (P3, P7)**
  - Follow `ESTreeIRGen-legacy-class.cpp:325-672` exact 12-step ES spec evaluation order:
    1. **Enter `classScope` with explicit RAII/scope guard (P7):**
       - Save `sema::LexicalScope *const prevLexScope = curLexScope_;` (mutable pointer-to-`LexicalScope`, matching `curLexScope_` at `DirectFuncEmitter.h:722`!).
       - Emit `CreateEnvironment` (or `CreateTopLevelEnvironment` if `curEnvDepth_ == 0`, matching `emitCreateInnerLoopEnv`) into `classEnvReg` while `curLexScope_` and `curEnvReg_` STILL reflect the enclosing outer scope (and if wide mode spills `classEnvReg`, complete the spill BEFORE switching `curLexScope_`!).
       - Switch `curLexScope_ = classNode->getScope();` and call `pushActiveEnv(curEnvDepth_ + 1, classEnvReg, meta.classScopeID);` (exact 3-arg signature `(envDepth, envReg, scopeID)`!).
       - **ClassExprName initialization (P3):** if `meta.classExprNameDecl != nullptr`:
         - When `enableTDZ_` is `true`: store `Empty` into `ClassExprName` slot and set `tdzState_[physID] = TdzState::Uninit`.
         - When `enableTDZ_` is `false`: store `undefined` into `ClassExprName` slot and set `tdzState_[physID] = TdzState::DefInit` (matching `ESTreeIRGen-func.cpp:936,991` so `class C { [C === undefined ? "ok" : "bad"]() {} }` never exposes raw `Empty` under default flags!).
    2. Evaluate `superClass` (if present) into an owned temp `superClsReg` (`ClassExprName` is in TDZ under `-Xenable-tdz` / `undefined` under default flags; private names not yet created).
    3. Emit `CreatePrivateName` for each `PrivateField` in `meta.orderedPrivateFields`, plus `?static_brand` (if `hasStaticPrivateMethod`) and `?instance_brand` (if `hasInstancePrivateMethod`), storing each into its `classScope` slot.
    4. If `classNode->instanceElementsInitFunctionInfo != nullptr`: enqueue `DirectFuncKind::InstanceElementsInit` (`incomingCapturedState` carrying `homeObjectSlot = meta.prototypeVarSlot`, `parentDirectScopeID = meta.classScopeID`, `incomingEnvDepth = curEnvDepth_`), emit `CreateClosure` with `curEnvReg_`, store into `meta.instElemInitFuncSlot`.
    5. Find explicit `constructor` `MethodDefinitionNode` (if any); enqueue either explicit constructor (`Regular` or lazy stub if `isLazyFunctionBody`, passing `parentNode = ctorMethodDef` so `getDirectLazyFunctionKind` returns `MethodDefinition`!) or `DirectFuncKind::ImplicitConstructor` (`classNode->implicitCtorFunctionInfo`), both with `incomingCapturedState = {homeObjectSlot = meta.prototypeVarSlot, clsConstructorSlot = meta.classVarSlot, clsInstElemInitSlot = meta.instElemInitFuncSlot}`, `parentDirectScopeID = meta.classScopeID`, and `incomingEnvDepth = curEnvDepth_`.
    6. Emit `CreateBaseClass(clsReg, protoReg, curEnvReg_, ctorFuncID)` or `CreateDerivedClass(clsReg, protoReg, curEnvReg_, superClsReg, ctorFuncID)`.
    7. Single pass over `classBody->_body`:
       - Skip `constructor`.
       - Private `MethodDefinitionNode`: compile closure (`isMethodDefinition = true`, `homeObjectSlot = isStatic ? meta.classVarSlot : meta.prototypeVarSlot`, name hint `"#m"` / `"get #m"` / `"set #m"`). Store into `funcOrGetterSlot` for `method`, `get`, and **standalone `PrivateSetter`** (P2!), or into `setterSlot` ONLY when `decl->kind == sema::Decl::Kind::PrivateGetterSetter && method->_kind == kw_.identSet`!
       - Public `MethodDefinitionNode`:
         - Computed: `keyReg = emitToPropertyKey(genExpr(method->_key))`, compile closure (`nameHint = {}`), call `HermesBuiltin_setFunctionName(fnReg, keyReg, prefix)` (`0` method, `1` get, `2` set).
         - Non-computed: literal string `keyReg`, compile closure with `nameHint` (`"name"`, `"get name"`, `"set name"`).
         - Define on `target = isStatic ? clsReg : protoReg` with `isEnum = false`: `DefineOwnByVal` for `method`, `DefineOwnGetterSetterByVal` for `get`/`set` (passing `undefined` for the absent accessor).
       - Computed `ClassPropertyNode`: `keyReg = emitToPropertyKey(genExpr(prop->_key))`, store into `meta.computedKeySlots[prop]`.
    8. Store `clsReg` into `ClassExprName` slot (if named, updating `tdzState_[physID] = DefInit`), `clsReg → meta.classVarSlot`, `protoReg → meta.prototypeVarSlot`.
    9. If `meta.hasStaticPrivateMethod`: emit `AddOwnPrivateBySym(clsReg, undefined, load(meta.staticBrandSlot))`.
    10. If `classNode->staticElementsInitFunctionInfo != nullptr`: enqueue `DirectFuncKind::StaticElementsInit` (`homeObjectSlot = meta.classVarSlot`, `parentDirectScopeID = meta.classScopeID`, `incomingEnvDepth = curEnvDepth_`), emit `CreateClosure` with `curEnvReg_`, and immediately call `Call1(staticInitFn, clsReg)`.
    11. **Exit `classScope` cleanly (P7):** `popActiveEnv(); curLexScope_ = prevLexScope; freeTemp(classEnvReg);` (ensuring any subsequent statement / debug location uses the restored outer `curLexScope_` and outer `curDirectScopeID_`!).
    12. For `ClassDeclarationNode`: store `clsReg` into outer `Decl::Kind::Class` binding (`semCtx_.getDeclarationDecl(node->_id)` — updating TDZ state to `DefInit`!). For `ClassExpressionNode`: return `clsReg` (into `dstReg` respecting `isUserLocalReg`!).
  - **Anonymous class `nameHint`**: match `ESTreeIRGen` (`let C = class {};` gets `C` via `nameHint` for `FunctionHeader::FunctionName` on constructor!).

- [ ] **Step 3.3: Emit `InstanceElementsInit`, `StaticElementsInit`, & `StaticBlock` (P6)**
  - **`emitInstanceElementsInitBody()`** (matching `ESTreeIRGen-legacy-class.cpp:1138-1305`):
    - `thisReg` = `LoadParam 0` (receiver is the newly constructed instance).
    - Track `bool hasCheckedDoubleInit = false;`
    - If `meta->hasInstancePrivateMethod`: emit double-init check (`PrivateIsIn(instBrand, thisReg)` → if true `emitThrowTypeError("Cannot initialize private field twice.")`, set `hasCheckedDoubleInit = true`), then `AddOwnPrivateBySym(thisReg, undefined, instBrand)`.
    - Iterate `classBody->_body` in source order:
      - Non-static `ClassPropertyNode`:
        - If `_computed`: load `keyReg` from `meta->computedKeySlots[prop]`; eval `_value` (or `undefined`); if anonymous fn/arrow/class (`isAnonymousFunctionDefinition(prop->_value)`), call `HermesBuiltin_setFunctionName(valReg, keyReg, 0)`; emit `DefineOwnByVal(thisReg, valReg, keyReg, /* isEnum */ true)`.
        - Else: literal string `propName`; eval `_value` with `nameHint = propName` (or `undefined`); emit `DefineOwnById[Long](thisReg, valReg, propName)` (or `DefineOwnByVal` for numeric/index keys, matching `ESTreeIRGen-legacy-class.cpp:1244-1275`!).
      - Non-static `ClassPrivatePropertyNode`:
        - Load `symReg` from `meta->privateFieldSlots[decl]`.
        - Eval `_value` (with `#name` hint) or `undefined` **BEFORE** double-init check (per ES spec!).
        - If `!hasCheckedDoubleInit`: emit `PrivateIsIn(symReg, thisReg)` → if true `emitThrowTypeError("Cannot initialize private field twice.")`; `hasCheckedDoubleInit = true`.
        - Emit `AddOwnPrivateBySym(thisReg, valReg, symReg)`.
    - Return `undefined`.
  - **`emitStaticElementsInitBody()`** (matching `ESTreeIRGen-legacy-class.cpp:949-1136` & **P6**):
    - `classReg` = `LoadParam 0` (`this` is the class constructor).
    - Iterate `classBody->_body` in source order:
      - Static `ClassPropertyNode`: same as instance field, targeting `classReg`.
      - Static `ClassPrivatePropertyNode`: load `symReg`, eval `_value` (or `undefined`), emit `AddOwnPrivateBySym(classReg, valReg, symReg)`.
      - `StaticBlockNode` (**P6 coherent closure tuple!**): emit `<static_block_i>` closure using the **exact same parent-env contract as `emitClosureForNode`**:
        - `envReg = getClosureParentEnvReg()` (which returns `curEnvReg_` when `StaticElementsInit` materialized its root env [e.g. under `DebugInfoSetting::ALL`], or `GetParentEnvironment 0` [= `meta->classScopeID`] when `StaticElementsInit` did not materialize a root env!),
        - `pending.incomingEnvDepth = curEnvDepth_`,
        - `pending.parentDirectScopeID = curDirectScopeID_` (which is `StaticElementsInit`'s root `DirectScopeID` [whose `parentID == meta->classScopeID`] when materialized, or `meta->classScopeID` when unmaterialized!),
        - `pending.parentScopeTable = scopeTable_`,
        - `pending.incomingCapturedState.homeObjectSlot = meta->classVarSlot`.
        - Thus `(envReg, incomingEnvDepth, parentDirectScopeID, parentScopeTable)` ALWAYS refer to the exact same physical `Environment` in both non-debug and `DebugInfoSetting::ALL` modes!
        - Emit `CreateClosure`, immediately `Call1(sbFn, classReg)`.
    - Return `undefined`.
  - **`emitStaticBlockBody()`**: emit `SB->_body` statements inside `SB->getScope()`, returning `undefined`!

- [ ] **Step 3.4: Private element expressions in `DirectFuncEmitter-expr.cpp`**
  - Add `lookupPrivateSlotInfo(const sema::Decl *decl)` walking active `activeEnvs_` + `DirectScopeTable::privateDecls` across `parentID` & `parentTable` (returning `{EnvSlotRef brandSlot, funcOrGetterSlot, setterSlot}` with exact runtime `envDepth`!).
  - **`#x in obj`** (`genBinaryExpr` when `llvh::isa<ESTree::PrivateNameNode>(bin->_left)`):
    - Evaluate `rhs = genExpr(bin->_right)`.
    - Load `symOrBrandReg` (`PrivateField` symbol via `emitDeclLoad` / `privateFieldSlots`, OR `brandSlot` via `lookupPrivateSlotInfo`).
    - Emit `emitPrivateIsIn(dst, symOrBrandReg, rhs)`.
  - **`obj.#x` / `obj?.#x`** (`genMemberExpr`, `genOptionalMemberExpr`, `createLRef`, `loadLRef`, `storeLRef`, `genCallExpr` for `obj.#m(...)` & `obj?.#m(...)`):
    - Add `DirectLRef::Kind::PrivateProp` storing `{objReg, decl}`.
    - Helper `emitPrivateLoad(uint32_t objReg, const sema::Decl *decl, uint32_t dstReg)`:
      - `PrivateField`: `sym = loadPrivateFieldSym(decl)`; `emitGetOwnPrivateBySym(dst, objReg, sym)`.
      - `PrivateMethod`: brand check (`PrivateIsIn(brand, objReg)` → throw `"Private element not found"`), load `funcOrGetterSlot` into `dst`.
      - `PrivateSetter`: brand check → `emitThrowTypeError("No field, method or getter with this name")`.
      - `PrivateGetter` / `PrivateGetterSetter`: brand check → load `funcOrGetterSlot` → `Call1(getter, objReg)` into `dst`!
    - Helper `emitPrivateStore(uint32_t objReg, const sema::Decl *decl, uint32_t valReg)`:
      - `PrivateField`: `sym = loadPrivateFieldSym(decl)`; `emitPutOwnPrivateBySym(objReg, valReg, sym)`.
      - `PrivateMethod`: brand check → `emitThrowTypeError("Cannot overwrite a private method.")`.
      - `PrivateGetter`: brand check → `emitThrowTypeError("No field or setter with this name")`.
      - `PrivateSetter`: brand check → load **`funcOrGetterSlot`** (P2!) → `Call2(setter, objReg, valReg)`!
      - `PrivateGetterSetter`: brand check → load **`setterSlot`** → `Call2(setter, objReg, valReg)`!
    - Make sure `obj.#x += 1`, `++obj.#x`, `obj.#x ||= 1`, `obj.#m(obj = other)`, and `obj?.#m(obj = other)` preserve `obj` receiver & single evaluation cleanly, AND respect `isUserLocalReg(dstReg)`!
  - Build `/tmp/sh-build-asan -- -j12`, run `HermesBCGenTests` + `APITests --gtest_filter='*Direct*'` + `test/BCGen/HBC/Direct/` green, `arc lint` clean, `sl commit`.

---

## Task 4: Enable Native ES6 Classes in Sema & DirectBCGen + Full Test Suite (`Direct/` Lit + `DebuggerTest` + `ResolverTest`)

**Files:**
- Modify: `lib/Sema/SemanticResolver.cpp` (remove the 4 `hasDirectBCUnsupported = true` assignments at lines 917, 936, 980, 1125; keep only `isGenerator || isAsync`)
- Modify: `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp` (add the 9 class/private/super `NodeKind`s to `DirectFunctionSupportChecker`'s allowlist)
- Modify: `unittests/AST/ResolverTest.cpp` (update `hasDirectBCUnsupported` expectation: `false` for classes/super/private, `true` for `async`/generator)
- Create: `test/BCGen/HBC/Direct/classes-basic.js`
- Create: `test/BCGen/HBC/Direct/classes-private-and-fields.js`
- Create: `test/BCGen/HBC/Direct/classes-lazy-and-fallback.js`
- Modify: `unittests/API/DebuggerTest.cpp` (add native Direct-class debugger & private-eval tests)

- [ ] **Step 4.1: Flip eligibility gates**
  - Remove `curFunctionInfo()->hasDirectBCUnsupported = true;` from `visit(ClassDeclarationNode *)`, `visit(ClassExpressionNode *)`, `visit(PrivateNameNode *)`, and `visit(SuperNode *, Node *)` in `lib/Sema/SemanticResolver.cpp`.
  - Add `ClassDeclaration`, `ClassExpression`, `ClassBody`, `ClassProperty`, `ClassPrivateProperty`, `MethodDefinition`, `StaticBlock`, `PrivateName`, and `Super` to `DirectFunctionSupportChecker`'s allowlist in `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`.
  - Audit `DirectFunctionSupportChecker::visit`: ensure `ClassDeclaration` / `ClassExpression` with unsupported Flow/JSX children (e.g. `TypeCastExpression` inside a field initializer) still reject cleanly by visiting children!

- [ ] **Step 4.2: Author comprehensive lit & C++ tests**
  - **`test/BCGen/HBC/Direct/classes-basic.js`** (`CHKBC` + `CHKOUT` under BOTH `-Xes6-block-scoping -Xenable-tdz` AND default flags!):
    - `%FileCheck` verifying Direct emission (`CreateBaseClass`, `CreateDerivedClass`, `CreateThisForSuper`, `ThrowIfThisInitialized`, `GetByIdWithReceiverLong`, `PutByValWithReceiver`, zero IR fallback!).
    - Base/derived classes, implicit & explicit constructors, `ProhibitInvoke`, `this` TDZ before `super()`, double `super()`, `super(...)` with **> 255 arguments** (exercising materialized-`argCountReg` `CallWithNewTargetLong` per P8!), derived constructor return coercion (object, function, `undefined`, primitive `TypeError`, return inside `try/finally`), `super.prop` / `super[k]` load/store/compound/update/call (`this` binding on getter/setter/method!), object-literal `super.prop` (without arrows and with arrows!), static/instance methods/getters/setters, computed method/field keys & `setFunctionName` (`fn.name`), inner `ClassExprName` constness & TDZ in `extends`/computed keys (**including `class C { [C === undefined ? "ok" : "bad"]() {} }` under default flags vs `ReferenceError` under `-Xenable-tdz` per P3/P4!**), nested `class A extends (class B {}) {}`, `class A { x = class B { #y = 1; }; }` (P5!), and classes inside `for`/`while` loops (capturing `for (let)` bindings!) and inside `finally`.
  - **`test/BCGen/HBC/Direct/classes-private-and-fields.js`** (`CHKBC` + `CHKOUT`):
    - Instance & static public/private fields (evaluation order, `undefined` default, computed field keys with anonymous fn/arrow/class `setFunctionName`), private methods, standalone private getters, **standalone private setters** (P2!), private getter/setter pairs, brand checks (`TypeError` on wrong receiver), double-init check via base constructor returning existing instance (`Cannot initialize private field twice.`), `#x in obj`, `obj?.#x` & `obj?.#m()`, compound/update/logical assignment on private fields & accessors, static blocks (separate `var` scope, `super`, `this`, private field/method access under BOTH non-debug and `-Xg3` per P6!, source-order interleaving with static fields).
  - **`test/BCGen/HBC/Direct/classes-lazy-and-fallback.js`** (`-O0 -eager` AND `-O0 -lazy`):
    - Lazy class constructors & methods (bodies > 200 B so `isLazyFunctionBody == true` under `-lazy`), including lazy `MethodDefinition` re-parsing!
    - Direct class containing `async` & `function*` methods reading/writing Direct private fields, invoking Direct private methods, standalone private getters, **standalone private setters** (P2!), getter/setter pairs, `#x in this`, reading/writing `super.prop`, and an `async` arrow inside a Direct derived constructor calling `super()`!
    - Wide-mode (`> 256` locals) function creating multiple sibling base & derived classes (including sibling classes inside loops at the same depth per P9, AND a mid-function normal→wide retry reading `ClassExprName`/private names inside computed keys per P4!), `CreateDerivedClass` (2 wide outs + 2 wide ins), `PutByValWithReceiver`, `GetByIdWithReceiverLong`, `GetOwnPrivateBySym`, `PutOwnPrivateBySym`, `PrivateIsIn`, `CreateThisForSuper`, and wide `super(...)` with `> 255` args!
  - **`unittests/API/DebuggerTest.cpp` (`DirectDebuggerTest`)**:
    - Breakpoints & stepping inside Direct class constructors, methods, field initializers, and static blocks (both eager & lazy, verifying static-block `super` & private access under `DebugInfoSetting::ALL` per P6!).
    - **Base constructor `evalInFrame("this")` & `evalInFrame("new.target")`** through BOTH Direct eval and IR-fallback eval (P1!).
    - Derived constructor `evalInFrame` pre-`super()` (`this` throws `ReferenceError`, `new.target` valid, `super(10)` initializes `this`!) and post-`super()` (`this`, `super.prop`).
    - Debugger `evalInFrame` **inside** a class heritage/computed key AND **immediately after** class evaluation verifying `curLexScope_` & `curDirectScopeID_` restoration (P7!).
    - `evalInFrame` accessing private `#field`, `#method()`, standalone `#setter = v` (P2!), `#getter`/`#setter`, `#x in this` inside a Direct class method (exercising BOTH Direct eval AND IR-fallback eval via `evalInFrame("(async () => { this.#setOnly = 5; return this.#x + this.#m(); })()")`!).

- [ ] **Step 4.3: Prove-can-fail, build, test & commit**
  - **Prove-can-fail** (3 mutations):
    1. Temporarily remove `ThrowIfThisInitialized` in `genSuperCallExpr` → verify double `super()` test in `classes-basic.js` FAILS.
    2. Temporarily skip double-init `PrivateIsIn` check in `emitInstanceElementsInitBody` → verify double-init test in `classes-private-and-fields.js` FAILS.
    3. Temporarily break `DirectBridgeCache::privateEntries` lookup in `ESTreeIRGen::getDeclDataPrivate` → verify `async` method calling Direct standalone private setter & private method in `classes-lazy-and-fallback.js` FAILS.
  - Restore all 3, rebuild `hermes hermesc hdb HermesASTTests HermesBCGenTests APITests APILeanTests` in `/tmp/sh-build-asan -- -j12`, run ALL unit tests + all 11 `test/BCGen/HBC/Direct/` lit tests green, verify `arc lint` clean, `sl commit`.

---

## Task 5: Full Verification Matrix (ASan+Debug+Debugger 5,317+ Suite, Differential Class/Private Parity, Release + JIT)

- [ ] **Step 5.1: Full ASan + Debug + Debugger + MemoryInstrumentation suite**
  - Run `hermes-lit -sv -j16` across the entire `test/` + `unittests/` tree in `/tmp/sh-build-asan`: require **0 unexpected failures**.
- [ ] **Step 5.2: Differential parity sweep across ALL existing Hermes ES6 class, `super`, private, & static-block tests**
  - Run every matching `test/hermes/` class / `super` / private / static-block test comparing `-Xdirect-hbc -O0 -eager` AND `-Xdirect-hbc -O0 -lazy` against `-O0 -eager`: require **100% output & exit-code parity** (fix any discovered semantic discrepancy and add a regression test!).
- [ ] **Step 5.3: Release + `HERMESVM_ALLOW_JIT=2` verification & compile-speed benchmark**
  - Rebuild `hermes hermesc hbcdump` in `/tmp/sh-build-release -- -j12`.
  - Run all non-debug `test/BCGen/HBC/Direct/*.js` (including all 3 new class test files!) with `-Xdirect-hbc -O0 -eager -Xjit=force`: require 100% pass.
  - Measure compile time on a class-heavy workload (e.g. `benchmarks/octane/typescript.js` plus a generated ES6 class stress benchmark with 500 classes/methods/private fields) confirming zero IR fallback (`-dump-bytecode` / compile speed `>= 10×` faster than `-O`!).
