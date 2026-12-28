# DirectBCGen Support for Generators and Async Functions

**Date:** 2026-12-23
**Status:** Revised after Codex Rounds 1–3 design review
**Scope:** Native Direct AST-to-HBC (`-Od`) emission of sync generators (`function*`), async functions (`async function`, `async () =>`, async methods), transformed async generators (`async function*`), `yield`, `yield*`, `await`, and `for await (... of ...)`, eliminating the last JavaScript language fallback from `DirectBCGen` to the IR pipeline.

---

## 1. Motivation & Goals

`DirectBCGen` (`lib/BCGen/HBC/DirectBCGen/`) currently falls back to the IR pipeline (`DirectPendingFallback`) for every generator and async function (`lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp:1138-1154`, `lib/Sema/SemanticResolver.cpp:1810-1812`). Those are the only remaining mainstream runtime JS constructs preventing an IR-free `hermesvm` build (`HERMES_ENABLE_IR_COMPILER=OFF`) and forcing DirectBCGen to carry Direct↔IR scope-bridging infrastructure (`DirectBridgeCache`, `compilePendingIRFallbacks`, `DirectScopeTable::fallbackModule`).

### Goals
1. Compile every generator and async function that Hermes compiles today natively in `DirectFuncEmitter` with **zero IR fallbacks** and **zero VM C++, GC, JIT, or bytecode-format changes** — reusing Static Hermes's existing `CreateGenerator`, `UIntSwitchImm`, `Environment`, `GeneratorPrototype`, `spawnAsync`, and `AsyncGenerator` runtime machinery.
2. Achieve full parity with (and targeted ES2023 improvements over) the IR pipeline (`ESTreeIRGen` + `LowerGeneratorFunction`) across `test262`, `mjsunit`, `test/hermes`, and `test/debugger` (including `-Xes6-block-scoping`, `-Xenable-tdz`, `-emit-async-break-check`, `-lazy`, `-Xg3`, and x86_64/arm64 JIT `-Xjit`), subject to the pre-existing Hermes-wide runtime/AST limitations explicitly cataloged in §12.
3. Single-pass emission inside `DirectFuncEmitter` with no post-bytecode HBC rewriter, no SSA/CFG IR construction, **`O(N)` cleanup code size** under nested `try/finally` and labeled transfers (one physical cleanup body per syntactic cleanup + one function-wide transfer dispatch table), and bounded spill/reload size **`O(N + Σ_y live(y))`** summed across all suspension points `y`.

### Non-Goals
- Removing the IR pipeline from CMake/Buck targets in the same change (separate follow-up once generator/async emission lands and passes full test262/mjsunit).
- Native VM frame suspension opcodes (`SaveGenerator`/`ResumeGenerator`).
- Redesigning Hermes's pre-existing `lib/AST/AsyncGenerator.cpp` transform, `04-AsyncIterator.js` / `02-AsyncFn.js` JS builtins, VM `FuncKind` (`Callable.cpp:146-166`), unmapped `arguments` (`JSArray.cpp:433-494`), or non-lexical JS direct `eval()` (`SemanticResolver.cpp:1188-1196`, `eval.cpp:150-160`), all of which affect IRGen identically (see §12).
- Top-level `await` (ES module syntax, unsupported in runtime non-module compilation).

---

## 2. Existing Runtime & Bytecode Contracts (Verified)

1. **`CreateGenerator` / `CreateGeneratorLongIndex`** (`include/hermes/BCGen/HBC/BytecodeList.def:902-905`, `lib/VM/Interpreter.cpp:122-171, 1686-1719`, `lib/VM/JIT/JitCompiler.cpp:1565-1566`):
   - `CreateGenerator dst, envReg, innerFuncID` creates `JSFunction(env = envReg, codeBlock = innerFuncID)` and wraps it in a `JSGeneratorObject`.
   - It does **not** forward `this`, `arguments`, or formal parameters from the caller frame; the outer function stores whatever the inner function needs into `envReg` before `CreateGenerator`.
   - `Interpreter::createGenerator_RJS` (`lib/VM/Interpreter.cpp:148-154`) inspects the **outer** function's `FunctionHeader::flags.getKind()`:
     - If `FuncKind::Async`, the `JSGeneratorObject` always uses `runtime.generatorPrototype` (never reading `outer.prototype`).
     - Otherwise (`FuncKind::Generator`), it reads `outer.prototype` (falling back to `runtime.generatorPrototype` if non-object).
2. **`GetParentEnvironment` vs. `GetEnvironment`** (`BytecodeList.def:286-295`, `Interpreter.cpp:1723-1744`):
   - Only `GetParentEnvironment(dst, level)` starts from the executing closure's environment (`level = 0` is `genEnv`); `GetEnvironment(dst, envReg, level)` requires an already initialized `envReg`.
3. **`GeneratorPrototype.next/throw/return`** (`lib/VM/JSLib/GeneratorPrototype.cpp:89-118`, `include/hermes/BCGen/GeneratorResumeMethod.h:15-19`):
   - Calls `Callable::executeCall2(innerFunc, runtime, innerFunc, Number((uint8_t)action), value)` where `Action::Next = 0`, `Action::Throw = 1`, `Action::Return = 2`.
   - Asserts `(*valueRes)->isObject()` (`GeneratorPrototype.cpp:114-116`): every normal return from `innerFunc` MUST return an iterator result object.
4. **`spawnAsync` & `JS_BUILTIN` calling convention** (`lib/InternalJavaScript/02-AsyncFn.js:87-174`, `include/hermes/FrontEndDefs/Builtins.def:180-183`, `lib/IRGen/ESTreeIRGen-func.cpp:757-765`):
   - `HermesBuiltin_spawnAsync`, `HermesBuiltin_makeAsyncIterator`, and `HermesBuiltin_awaitAsyncGenerator` are **`JS_BUILTIN`s** (at/after `MARK_FIRST_JS_BUILTIN`), so they MUST be called via `emitGetBuiltinClosure` + `emitCallSequenceVals` (passing `ExprVal::makeReg(...)` args, `this = undefined`), **never** via `emitBuiltinCall` (`CallBuiltin`).
   - `HermesBuiltin_copyRestArgs` and `HermesBuiltin_getMethod` are native `PRIVATE_BUILTIN`s (`Builtins.def:153, 157`), callable via `emitBuiltinCall` (with register numbers) or `emitBuiltinCallVals` (with `ExprVal`, e.g. `ExprVal::makeNumber(K)`).
5. **Async generators (`async function*`)** (`lib/AST/AsyncGenerator.cpp:47-249`, `lib/BCGen/HBC/HBC.cpp:170-180`, `lib/IRGen/ESTreeIRGen-func.cpp:104-110, 143-151`):
   - `transformAsyncGenerators()` runs in `transformASTForCompilation()` before Sema (for eager code) and in `compileLazyFunctionWorker` (`HBC.cpp:170`) before `resolveASTLazy` (for lazy stubs).
   - Eager `async function*` in normal positions arrives transformed into an ordinary wrapper function (`_async = false, _generator = false`) plus an inner sync `function*` calling `_awaitAsyncGenerator` / `_asyncGeneratorDelegate` / `_wrapAsyncGenerator`.
   - Because `AsyncGenerator.cpp:47-186` has traversal gaps (e.g. parameter initializers, `await` operands) and leaves lazy stubs untransformed until reparsed, AST nodes with **both** `_async && _generator` can reach `buildLazyStubFunction` or role selection. `ESTreeIRGen-func.cpp:104-110, 143-151` checks `isAsync` **before** `isGenerator` (producing `FuncKind::Async`); `DirectBCGen` matches that exact precedence (§3).
   - Inside `for await (... of ...)`, `needsOverloadYield = !isFromAsyncFunction_` (`true` inside a transformed `async function*`'s inner `function*`, `false` inside plain `async function` / `async () =>`; matching `ESTreeIRGen-stmt.cpp:988-994`).
6. **HBC `ExceptionHandlerTable` & `UIntSwitchImm` invariants**:
   - Both `Interpreter.cpp:3472` (`findCatchTargetOffset(CUROFFSET)`) and x86_64/arm64 JIT (`lib/VM/JIT/x86-64/JitEmitter.h:2482`, `lib/VM/JIT/arm64/JitEmitter.h:1317`, `lib/VM/JIT/DiscoverBB.cpp:42-76`) dispatch exceptions strictly by flat PC range `[start, end) -> target`. Jumping from `UIntSwitchImm` directly into a resume label inside `[start, end)` is valid in both the interpreter and both JITs.
   - `UIntSwitchImm` reads **signed `int32_t`** offsets relative to the switch instruction (`Interpreter.cpp:3110-3114`, `JitCompiler.cpp:1060-1062`, `DirectFuncEmitter.cpp:2723-2741`), so placing `UIntSwitchImm` tables at the bottom of `inner` works with existing `finalizeBytecode()` unchanged.
7. **`StoreToEnvironment` / `StoreToEnvironmentL` GC safety** (`Interpreter.cpp:1803-1813`):
   - Writes any `HermesValue` (including `Empty`, `NativeUInt32`, `JSObject`, `Symbol`, `BigInt`) with full Hades GC write barriers; slot indices are `UInt16` (`0..65535`, allowing up to **65,536** slots per environment, `DirectFuncEmitter.cpp:3434-3461`).

---

## 3. Architecture Overview: Orthogonal `DirectGenRole` & Outer/Inner Pair

Do **not** overload `DirectFuncKind` (`DirectFuncEmitter.h:101-107`), which `DirectFuncEmitter.cpp:346-369, 230-235, 2806-2843` uses to distinguish synthetic class helpers from AST functions. Instead, keep `funcKind_ = DirectFuncKind::Regular` for all source AST functions and add an orthogonal field on `DirectPendingFunc` and `DirectFuncEmitter`:

```cpp
enum class DirectGenRole : uint8_t {
  None,
  GeneratorOuter, // outer wrapper of sync `function*`
  AsyncOuter,     // outer wrapper of `async function` / `async () =>` (and any residual `_async && _generator`)
  GeneratorInner, // state-machine inner function for both sync & async
};
```

### Role Property Table

| Property | `GeneratorOuter` | `AsyncOuter` | `GeneratorInner` |
|---|---|---|---|
| `semInfo_` | `funcNode->getSemInfo()` | `funcNode->getSemInfo()` | `funcNode->getSemInfo()` |
| `strictMode_` | source strictness | source strictness | source strictness |
| `isArrowLike_` | `false` | `semInfo_->arrow` | `semInfo_->arrow` |
| `getFuncSourceRange()` | `overrideSourceRange_.isValid() ? overrideSourceRange_ : getDirectFunctionRange(funcNode_, parentNode_)` | same | same (`overrideSourceRange` copied from outer's `getFuncSourceRange()`) |
| `FunctionHeader::flags.kind` | `FuncKind::Generator` | `FuncKind::Async` | `FuncKind::Normal` |
| `ProhibitInvoke` | `Construct` | `Construct` | `Construct` |
| `ParamCount` | `countExpectedParamsIncludingThis(...)` | `countExpectedParamsIncludingThis(...)` | `3` (`this`, `action`, `value`) |
| `incomingEnvDepth_` | `D_parent` | `D_parent` | `D_gen = D_parent + 1` |
| `curCapturedState_` | owns `$this`/`$arguments` in `genEnv`; preserves `homeObjectSlot` | non-arrow: owns `$this`/`$arguments` in `genEnv` + `homeObjectSlot`; `async () =>`: inherits **full** `incomingCapturedState` (including `thisSlot`, `newTargetSlot`, `argumentsSlot`, `homeObjectSlot`, `clsConstructorSlot`, `clsInstElemInitSlot` for derived-ctor `async () => super()`) | identical to its outer (`curCapturedState_` resolved at `D_gen` or ancestor depth `<= D_parent`) |
| `compiledChildIDs_` key | `(fn, Regular)` (normal child closure cache) | `(fn, Regular)` | **never** inserted in `(fn, Regular)` — reserved directly by its outer |

### `FuncKind` & Role Precedence (Matching IRGen Parity for Eager & Lazy `async function*`)
- **`computeDirectFuncKind(fn)` (`DirectFuncEmitter.cpp:291-299`):** change order to check **`if (ESTree::isAsync(fn)) return FuncKind::Async;`** **before** `if (ESTree::isGenerator(fn)) return FuncKind::Generator;` (matching `ESTreeIRGen-func.cpp:104-110, 143-151`!).
  - This fixes the lazy `async function*` stub mismatch: before invocation, lazy `async function*` gets `FuncKind::Async` + `ProhibitInvoke::Construct` (matching IRGen's `Object.getPrototypeOf(g)` and `hasOwnProperty("prototype")`), and upon lazy invocation `HBC.cpp:170` runs `transformASTForCompilation` before `generateBytecodeFunctionLazyDirect`.
- **Role selection (`emitClosureForNode`, `DirectFuncEmitter.cpp:3786-3848` & `generateBytecodeFunctionLazyDirect`, `DirectBCGen.cpp:1286-1299`):**
  - Check **`if (ESTree::isAsync(fn))` → `DirectGenRole::AsyncOuter`** **before** `if (ESTree::isGenerator(fn))` → `DirectGenRole::GeneratorOuter`, else `DirectGenRole::None`.
  - Any residual untransformed `_async && _generator` node (e.g. inside a parameter default `function f(x = async function*(){yield 1}){}` or an `await` operand, see §12.5) therefore takes the exact same async-first path as `ESTreeIRGen-func.cpp:143-151`, with zero IR fallback.
- **Lazy root compilation:** When `root.genRole` is `GeneratorOuter` or `AsyncOuter`, `outer` emits into `lazyFuncID` (`tx.lazyRootReplacement`), while its synchronous `GeneratorInner` receives a fresh `innerFuncID` staged in `tx.stagedFunctions` (**never** `tx.lazyRootReplacement`).

### Synchronous Inner-Before-Outer Sizing, Transaction Staging, & Retry Safety
1. In `DirectFuncEmitter::emit()` when `genRole_` is `GeneratorOuter` or `AsyncOuter`:
   - Build the immutable **`DirectGeneratorLayout`** (§4) **once** (creating `genScopeID` in `modCtx_.scopeTable` and computing all fixed slot indices, loop descriptors, class metadata, home-object slots, cleanup completion slots, `hasSuspensions`, and `initialBodyTdz`).
   - If `layout.fixedEnvSize > 65536`, report directly via **`context_.getSourceErrorManager().error(getFuncSourceRange().Start, "Error encoding bytecode")`** (do **not** use `stageError()`, which is only flushed at `DirectFuncEmitter.cpp:502` after this early return!) and return `nullptr`.
   - Reserve `uint32_t innerFuncID = modCtx_.bm.getNumFunctions(); modCtx_.bm.addFunction();` (`DirectBCGen.cpp:954-959`; rolled back atomically by `DirectBatchTransaction` on failure).
   - Construct `DirectPendingFunc innerPending` explicitly with:
     - `kind = DirectFuncKind::Regular`, `genRole = DirectGenRole::GeneratorInner`, `funcID = innerFuncID`, `funcNode = funcNode_`, `parentNode = parentNode_`,
     - `overrideSourceRange = getFuncSourceRange()` (preserving lazy-root source ranges such as `({ *m(){ 'show source'; yield 1 } }).m.toString()`),
     - `incomingEnvDepth = D_gen`, `parentDirectScopeID = layout.genScopeID`, **`parentScopeTable = &modCtx_.scopeTable`** (never copying outer's `parentScopeTable_`, which may be `nullptr`),
     - `incomingCapturedState = curCapturedState_`, `isGlobalProgram = false`, `isEval = false`, `isLazyRoot = false`, `isLazyStub = false`,
     - `originalName`: matching `ESTreeIRGen-func.cpp:621, 752` — for sync `GeneratorOuter`, `originalName_.isValid() ? originalName_ : genAnonymousLabelName("")`; for `AsyncOuter`, `genAnonymousLabelName(originalName_.isValid() ? originalName_.str() : "")` (preserving `?anon_N_<name>` expected by `test/debugger/step-in-async.js`).
   - Run `DirectFuncEmitter innerEmitter(modCtx_, innerPending, layout)` **synchronously — BEFORE taking `outer`'s `LiteralBufferSnapshot` and BEFORE `outer`'s normal/wide attempt loop!**
     - Nested generators inside `inner` are still enqueued onto `modCtx_.worklist` (recursion depth is strictly 1).
     - `innerEmitter.emit()` runs its own normal→wide retry loop with its own `LiteralBufferSnapshot`, returning its completed `BytecodeFunction` and **deferring its `StagedDebugData` entry until AFTER `outer` stages its own `StagedDebugData`** (or sorting `tx.stagedDebugData` by ascending `funcID` at commit, since `outerFuncID < innerFuncID` always!). Staging `outer`'s debug data **before** `inner`'s guarantees `DebugInfo.cpp:103-116` matches `outer`'s prologue on multi-line generator header-line breakpoints (e.g. `function* g(a) {\n  yield a;\n}`) instead of binding to `inner`'s cold blocks!
     - If `innerEmitter.emit()` returns `nullptr`, `outer` returns `nullptr` immediately (the batch transaction rolls back `innerFuncID` and all staged entries).
   - Stage the completed inner `BytecodeFunction` using C++17 aggregate initialization (`DirectMeta.h:252-256`, `DirectBCGen.cpp:275-283`):
     ```cpp
     modCtx_.tx.stagedFunctions.push_back(
         DirectBatchTransaction::StagedFunction{
             innerFuncID, std::move(innerBcFunc)});
     ```
     (**never** `emplace_back(id, func)` on the C++17 aggregate and **never** `bm.setFunction()` directly, so `tx.stagedDebugData` lookup at `DirectBCGen.cpp:573-596` always finds `innerFuncID`!).
   - Compute `uint64_t totalSlots = uint64_t(layout.fixedEnvSize) + uint64_t(innerEmitter.getMaxSpillSlots());` — if `totalSlots > 65536`, report directly via `context_.getSourceErrorManager().error(getFuncSourceRange().Start, "Error encoding bytecode")` and return `nullptr`.
   - Reacquire `DirectScopeTable::ScopeEntry &entry = modCtx_.scopeTable.scopes[layout.genScopeID - 1]` **by index** (never holding a raw pointer across vector growth while `inner` ran!), append `maxSpill` `nullptr` descriptors to `entry.slotDecls`, set `entry.envSize = static_cast<uint32_t>(totalSlots)` (preserving `entry.slotDecls.size() == entry.envSize`, `DirectBCGen.cpp:790-798`), and store `finalGenEnvSize_ = entry.envSize`.
   - NOW take `outer`'s `LiteralBufferSnapshot` (`DirectFuncEmitter.cpp:486`) and run `outer`'s normal/wide emission loop (reading `rootEnvSize_ = finalGenEnvSize_`). If `outer` retries in wide mode, `restoreLiteralBuffers(outerLitSnap)` only truncates `outer`'s own allocations — `inner`'s literal buffers, `{value, done}` object shapes, and `innerFuncID` remain intact.

---

## 4. `DirectGeneratorLayout` & Generator Environment (`genEnv`)

### Separating Immutable Layout from Per-Attempt Mutable State
Because `LoopEnvInfo` (`DirectFuncEmitter.cpp:2003-2011, 2084-2100`) and `declStorage_` (`DirectFuncEmitter-stmt.cpp:645-662`) hold mutable per-attempt register numbers and active storage mappings, **never** share mutable `LoopEnvInfo` or `declStorage_` between `outer` and `inner` or across wide-mode retries.

Split into:
- **`DirectGeneratorLayout` (immutable, constructed once before `inner` and `outer`):**
  - `DirectScopeID genScopeID` (`envDepth = D_gen = D_parent + 1`).
  - `bool hasSuspensions`: computed during the single prepass over `funcNode`'s executable AST (stopping at nested function boundaries) — `true` iff any `YieldExpression`, `AwaitExpression`, or `ForOfStatement._await` appears in the function body.
  - `TdzStateMap initialBodyTdz`: computed **statically during the immutable prepass** (before `inner` runs — zero ordering dependency on `outer`!) for sync `GeneratorOuter`→`GeneratorInner` handoff: seeds BOTH `semInfo_->getParameterScope()->decls` (`Parameter` → `TdzState::DefInit`, avoiding redundant `ThrowIfEmpty` when `hasParameterExpressions` puts params in a separate scope, `SemanticResolver.cpp:1969-1995`) AND `semInfo_->getFunctionBodyScope()->decls` (under `enableTDZ_`: `Let`/`Const`/`Class` → `TdzState::Uninit`, `Var`/hoisted `FunctionDeclaration` → `TdzState::DefInit`, matching `DirectFuncEmitter.cpp:2484-2513`).
  - `std::vector<std::pair<const sema::Decl *, DeclStorage>> envDeclStorage` — ALL user declarations forced to `DeclStorage::Kind::EnvSlot`: force `materializeRoot_ = true` (`DirectFuncEmitter.cpp:1422-1424`), `forceAllEnv = true` in root-owned and loop-owned scopes (`:1435, 1688, 2028-2054, 2066-2078`), AND create the outer header env for `ForBodyEnv` loops whenever `forBodyHeadScope && scopeOwner_.lookup(forBodyHeadScope) == loopNode && scopeHasAllocatableDecls(forBodyHeadScope, kw_)` (updating BOTH `:1378` AND `:1613-1675`, NOT a literal `true` for headerless loops!), in **both** `outer` and `inner`. Zero user declarations ever receive `LocalReg`.
  - `llvh::SmallVector<const ESTree::Node *, 4> loopPreOrder`, `loopOwnedScopes`, `scopeOwner`, and immutable **`LoopEnvDesc`** per capturing loop (`kind`, `iterScopeID`, `iterEnvDepth`, `iterEnvSize`, `outerScopeID`, `outerEnvDepth`, `outerEnvSize`, `forVarCopies` `[decl, outerEnvSlot, innerEnvSlot]`, `scopedCarryDecls`).
  - `classMetaMap` and `objHomeObjectSlots`.
  - Generator hidden slot indices in `genEnv` (all allocated past `numVisibleSlots`):
    - `$state`: `uint8` (`0 = SuspendedStart`, `1 = SuspendedYield`, `2 = Executing`, `3 = Completed`)
    - `$resumeIdx`: `uint32` `UIntSwitchImm` index (`0 .. M`)
    - `$handoffVal`: transient handoff slot consumed immediately on entry to a cleanup's `genReturnLabel` or `L_transferDispatch` (never held live across user code or `yield`)
    - `$this` *(non-arrow only)*, `$newTarget` *(non-arrow if needed)*, `$arguments` *(non-arrow if needed — see §5 & §10.1)*
    - `$rawParam[0..K-1]` and optional `$rawRest` *(async only)*
    - Per-cleanup private completion pairs `(finKind_i, finVal_i)` for every cleanup-bearing construct (`try/finally`, `for-of`, `for-await-of`, `ArrayPattern`) in `inner` (indexed by `const ESTree::Node *` in `layout.cleanupSlots`)
    - `spillBaseSlot`: first slot index of `$spill[0 .. maxSpill - 1]`
  - `uint32_t fixedEnvSize` (`== spillBaseSlot`, checked `<= 65536` via `uint64_t` arithmetic including all cleanup and handoff slots).
- **Per-emitter, per-attempt mutable state (reset in `resetForAttempt()` / `assignFixedRegisters()`):**
  - Fresh `loopEnvRegs_` (`envReg`, `outerEnvReg`, `scopedFirstReg`, `scopedCarryRegs`), fresh `declStorage_` copied from `layout.envDeclStorage`, fresh `rootEnvSize_ = finalGenEnvSize_` (in `outer`), fresh `iterResultShapes_` cache, fresh `liveTempRegs_`, `activeFixedRegs_`, `genResumeLabels_`, and `transferTargets_`.

---

## 5. Outer Function Emission (`GeneratorOuter` & `AsyncOuter`)

### 5.1 Sync Generator (`GeneratorOuter`)
`yield` is syntactically illegal in `FormalParameters[+Yield, ~Await]`. Per ES2023 §10.2.11 + §27.5.3.1, **`GeneratorOuter` completes full declaration instantiation synchronously before `CreateGenerator`**:

1. Create `genEnv` into `rootEnvReg_` with `rootEnvSize_ = finalGenEnvSize_` (`CreateTopLevelEnvironment` if `incomingEnvDepth_ == 0`, else `CreateFunctionEnvironment` if `rootEnvSize_ <= UINT8_MAX`, else `CreateEnvironment`). Set `curEnvDepth_ = D_gen`, `curEnvReg_ = rootEnvReg_`, `curDirectScopeID_ = layout.genScopeID`.
2. Store `$this` (`LoadParam 0` strict / `LoadThisNS` loose) into `genEnv[$this]`.
3. If `$arguments` slot is allocated (when `usesArguments || containsArrowFunctionsUsingArguments || anyLocalEval || debugMode_`): initialize `r_args = undefined`, reify via **`ReifyArgumentsStrict` when `strictMode_ || !semInfo_->simpleParameterList`**, else `ReifyArgumentsLoose` (targeted ES2023 improvement over IRGen so non-simple sloppy parameters get unmapped arguments with throwing `.callee`, see §12.1), and store into `genEnv[$arguments]`.
4. Run formal parameter initialization directly into `genEnv` (TDZ `Empty` init for `!simpleParameterList`, `LoadParam`, `copyRestArgs`, defaults via `emitOptionalInit`, destructuring via `emitDestructuringStore`, closures in defaults capturing `genEnv` at depth `D_gen`).
5. **Run `emitScopeDeclarations(semInfo_->getFunctionBodyScope())` in `GeneratorOuter`** (copying matching parameter bindings into distinct body `var` slots when `hasParameterExpressions` is true, initializing body `var`s to `undefined`, initializing body `let`/`const` TDZ slots to `Empty`, and emitting hoisted `FunctionDeclaration`s).
   - Ensures escaped default-parameter closures (e.g. `let set; function* g(a=1, b=(set=x=>a=x)){var a; yield a}; const it=g(); set(9); it.next()`) mutate the parameter binding *after* the body `var a` already received its call-time snapshot `1`.
6. Store `$state = 0` (`SuspendedStart`) and `$resumeIdx = 0` into `genEnv`.
7. Emit `CreateGenerator[LongIndex] genReg, rootEnvReg_, innerFuncID`.
8. Emit `Ret genReg`.

### 5.2 Async Function & Async Arrow (`AsyncOuter`)
Per ES2023 §27.7.5.1, throws during async parameter initialization MUST reject the returned Promise. `AsyncOuter` performs only non-throwing call-frame capture:

1. Create `genEnv` into `rootEnvReg_` with `rootEnvSize_ = finalGenEnvSize_`.
2. For **non-arrow** `async function` / `async method` (`!isArrowLike_`):
   - Store `$this` (`LoadParam 0` strict / `LoadThisNS` loose) into `genEnv[$this]`.
   - If `$arguments` slot is allocated: reify via `ReifyArgumentsStrict` (when `strictMode_ || !semInfo_->simpleParameterList`) or `ReifyArgumentsLoose`, and store into `genEnv[$arguments]`.
   - *(For **arrow** `async () =>`: skip step 2 completely — even under `debugMode_`, an arrow never owns `$this` or `$arguments`; it inherits `incomingCapturedState` from the nearest enclosing non-arrow function, see §10.1!)*
3. For each formal parameter `i = 0 .. K-1` before `...rest` (skipping Flow `this`): `LoadParam[Long] tmp, i + 1`, `StoreToEnv rootEnvReg_, $rawParam[i], tmp`.
4. If `...rest` exists at index `K`: emit `emitBuiltinCallVals(tmp, BuiltinMethod::HermesBuiltin_copyRestArgs, {ExprVal::makeNumber(static_cast<double>(K))})`, `StoreToEnv rootEnvReg_, $rawRest, tmp`.
5. Store `$state = 0` (`SuspendedStart`) and `$resumeIdx = 0` into `genEnv`.
6. Emit `CreateGenerator[LongIndex] genReg, rootEnvReg_, innerFuncID`.
7. Emit `emitGetBuiltinClosure(spawnReg, BuiltinMethod::HermesBuiltin_spawnAsync)` and `emitCallSequenceVals(promReg, spawnReg, undefReg, {ExprVal::makeReg(genReg, /* isTemp */ false)})`.
8. Emit `Ret promReg`.

---

## 6. Inner Function State Machine (`GeneratorInner`)

### 6.1 Register, Environment Depth, & Captured-State Setup
- `GeneratorInner` receives `incomingEnvDepth_ = D_gen` and `parentDirectScopeID_ = layout.genScopeID`.
- Override the ordinary root-depth increment in `assignFixedRegisters()` (`DirectFuncEmitter.cpp:2103-2108`) on **every** attempt (normal and wide retry): `GeneratorInner` sets `curEnvDepth_ = D_gen`, `curEnvReg_ = rootEnvReg_`, `curDirectScopeID_ = layout.genScopeID`, and seeds `envStack_` with `ActiveEnvFrame{D_gen, rootEnvReg_, layout.genScopeID}`.
  - Ancestor lookup `loadEnvRegForDepth(d)` (`DirectFuncEmitter.cpp:3366-3388`) finds `d == D_gen` on `envStack_` (`rootEnvReg_`), and for `d < D_gen` computes `parentDelta = D_gen - d` (`1` = `outer`'s parent env, etc.) via `GetParentEnvironment(dst, parentDelta)`.
- Fixed registers allocated in `GeneratorInner` (all reserved in `assignFixedRegisters()`, never part of `freeTempRegs_`):
  - `rootEnvReg_` (populated at entry via **`GetParentEnvironment(rootEnvReg_, 0)`** — never spilled),
  - `actionReg_` (`LoadParam 1` — never spilled),
  - `valueReg_` (`LoadParam 2` — never spilled; always copied to a fresh temp/dst before any subsequent `yield`),
  - **`genScratchReg_`** (dedicated fixed scratch register used by `entry` for `$state`, `L_dispatch` for `$resumeIdx`, `L_transferDispatch` for `tid`, and `L_completeReturn` for `$handoffVal` — guaranteed never to collide with `actionReg_`, `valueReg_`, or any live temp/loop iterator register across any transfer edge!),
  - Loop fixed registers (`envReg`, `outerEnvReg`, `scopedFirstReg`, `scopedCarryRegs`) tracked via `activeFixedRegs_` while each loop is active.
- **Centralized captured-`arguments` predicate:** `bool useCapturedArguments(const sema::Decl *decl) const` returning `true` when `curCapturedState_.argumentsSlot.isValid() && (isArrowLike_ || isGeneratorInner() || !decl->scope || decl->scope->parentFunction != semInfo_)`, applied uniformly in:
  1. `emitDeclLoad` (`DirectFuncEmitter.cpp:3486`),
  2. `genMemberExpr` `arguments.length` / `arguments[i]` fast path (`DirectFuncEmitter-expr.cpp:1422`),
  3. `genCallExpr` `f.apply(x, arguments)` fast path (`DirectFuncEmitter-expr.cpp:2618-2633` — disabled whenever `useCapturedArguments` is true).
- `genThisExpr` (`DirectFuncEmitter-expr.cpp:596`) and `emitLoadNewTarget` (`DirectFuncEmitter-expr.cpp:880`) read from `curCapturedState_.thisSlot` / `curCapturedState_.newTargetSlot` for `isGeneratorInner()` (non-arrow `function*`/`async function` produce `undefined` for `new.target`; `async () =>` inherits parent's full constructor/arrow captured state).

### 6.2 Entry Dispatch, Cold Exits, & Outermost Body Layout
Every instruction before `L_case0` is **strictly non-throwing (`kDbgNone`)** and runs inside `ScopedSyntheticGenCode` (§10.2), emitting **zero** user debug locations before `L_case0`. All cold/throwing exits (`L_suspendedStartAbrupt`, `L_completed`, `L_dispatch`, `L_throwExecuting`, `L_uncaught`, `L_completeReturn`, `L_transferDispatch`) are emitted **after** `L_bodyEnd` — and because `outer`'s `StagedDebugData` is staged before `inner`'s (§3), header-line breakpoints (multi-line or single-line line-only) bind to `outer`'s prologue while single-line body-column breakpoints bind to `L_case0`, never to cold exits.

For the function-entry `AsyncBreakCheck` (`emitAsyncBreakCheck_ == true`) and cold-block `Throw` instructions (`L_uncaught`, `L_completed`, `L_suspendedStartAbrupt`, `L_throwExecuting`):
- When `layout.hasSuspensions == true`, emit `emitAsyncBreakCheck()` at the top of **`L_dispatch`** (physically **after** `L_bodyEnd`, explicitly exempted from `ScopedSyntheticGenCode`'s `line=0` suppression, with valid `explicitLoc = getFuncSourceRange().Start`, coherent root `DebugScopingInfo` `(rootEnvReg_, semInfo_->getFunctionBodyScope(), layout.genScopeID)`, and **`statement = 0`** — resetting `statementCount_` to `0` rather than inheriting the last body statement ID!). Because `outer` precedes `inner` in `DebugInfo` and `L_case0` precedes `L_dispatch` inside `inner`, line breakpoints never bind to `L_dispatch`; because `statement == 0`, ordinary debugger stepping (`Debugger.cpp:455-466`) skips `L_dispatch` when stepping into initial or subsequent `.next()` calls; and because it carries a valid nonzero line + real `envIdx` (`DebugInfo.cpp:250-280`, `Debugger.cpp:1132-1140`), an async debugger interrupt stopping there can inspect root generator variables (such as `a` in `function* g(a){yield 0;yield a}`).
- Give the cold-block `Throw` instructions in `L_uncaught`, `L_completed`, `L_suspendedStartAbrupt`, and `L_throwExecuting` the same explicit debug record (`explicitLoc = getFuncSourceRange().Start`, coherent root `DebugScopingInfo`, `statement = 0`), so pausing on `pauseOnThrow uncaught` at `L_uncaught`'s rethrow (which `Interpreter.cpp:1488` treats as a fresh throw after `Catch`) and stepping (`Debugger.cpp:367-369`) always sees a valid location and root scope instead of asserting on a `line=0` gap.
- When `layout.hasSuspensions == false` (`entry` falls straight into `L_case0`), emit `emitAsyncBreakCheck()` at the top of `L_case0` with the same root `DebugScopingInfo` and `statement = 0`.

Before emitting the body, **seed `genResumeLabels_` with index `0` = `L_case0`** so the first suspension point receives index `1`, and initialize the outermost generator `SurroundingTry` (`genOuterTry_`) explicitly with `cleanupDepth = 0`, `parentCleanup = nullptr`, and `genReturnTarget = &L_completeReturn` (calling `enterTry(genOuterTry_)` right before `L_case0`, `leaveTry(genOuterTry_)` at `L_bodyEnd`, binding `L_uncaught`, and calling `finalizeTryHandlers(genOuterTry_)` right after binding `L_uncaught`).

```text
entry:  [ScopedSyntheticGenCode — strictly non-throwing, zero user locations!]
  GetParentEnvironment rootEnvReg_, 0
  LoadParam actionReg_, 1
  LoadParam valueReg_, 2
  LoadFromEnv genScratchReg_, rootEnvReg_, $state

  // 1. Re-entrancy check: state === Executing (2) -> throw TypeError WITHOUT
  //    mutating $state (intentional ES2023 §27.5.3.2 fix over
  //    LowerGeneratorFunction.cpp:673-679).
  JStrictEqual L_throwExecuting, genScratchReg_, 2

  // 2. Completed check: state === Completed (3)
  JStrictEqual L_completed, genScratchReg_, 3

  // 3. SuspendedStart (0): Throw/Return jump to cold exit AFTER user body
  JStrictNotEqual L_enterDispatch, genScratchReg_, 0
  JStrictNotEqual L_suspendedStartAbrupt, actionReg_, 0

L_enterDispatch:
  StoreToEnv rootEnvReg_, $state, 2                  // Executing
  // Single-pass upfront check from layout.hasSuspensions:
  // If layout.hasSuspensions == true:  JmpLong L_dispatch
  // If layout.hasSuspensions == false: fall straight into L_case0!

// === Outermost generator body try [L_case0 .. L_bodyEnd) -> L_uncaught ===
// genOuterTry_: cleanupDepth = 0, parentCleanup = nullptr,
//               genReturnTarget = &L_completeReturn
L_case0:  [genResumeLabels_[0]; user source location & coherent root scope]
  // If !layout.hasSuspensions && emitAsyncBreakCheck_: AsyncBreakCheck
  // AsyncOuter inner only: init formal params from $rawParam[]/$rawRest +
  // emitScopeDeclarations(functionBodyScope).
  // GeneratorOuter inner: body decls already instantiated in outer; seed
  // curTdzState_ = layout.initialBodyTdz and emit user body statements.
  <user body statements>
  // Implicit fallthrough:
  StoreToEnv rootEnvReg_, $handoffVal, undefined
  Jmp L_completeReturn
L_bodyEnd:  // leaveTry(genOuterTry_) closes [L_case0 .. L_bodyEnd) here!

// === Cold synthetic blocks (AFTER user body, inside ScopedSyntheticGenCode) ===
L_uncaught:  // genOuterTry_.catchLabel (depth 0, sorted LAST via finalizeTryHandlers)
  Catch genScratchReg_
  StoreToEnv rootEnvReg_, $state, 3                  // Completed
  Throw genScratchReg_

L_completeReturn:
  StoreToEnv rootEnvReg_, $state, 3                  // Completed
  LoadFromEnv genScratchReg_, rootEnvReg_, $handoffVal
  Ret makeIterResult(genScratchReg_, /* done */ true)

L_suspendedStartAbrupt:
  StoreToEnv rootEnvReg_, $state, 3                  // Completed
  JStrictNotEqual L_startReturn, actionReg_, 1
  Throw valueReg_                                    // Action::Throw at SuspendedStart
L_startReturn:
  Ret makeIterResult(valueReg_, /* done */ true)     // Action::Return at SuspendedStart

L_completed:
  JStrictNotEqual L_completedNotThrow, actionReg_, 1
  Throw valueReg_
L_completedNotThrow:
  JStrictNotEqual L_completedNext, actionReg_, 2
  Ret makeIterResult(valueReg_, /* done */ true)
L_completedNext:
  Ret makeIterResult(undefined, /* done */ true)

L_dispatch:  // emitted iff layout.hasSuspensions == true (placed BEFORE L_throwExecuting!)
  // If emitAsyncBreakCheck_: explicitly exempt from ScopedSyntheticGenCode's
  // line=0 suppression — emit AsyncBreakCheck with explicitLoc =
  // getFuncSourceRange().Start, coherent root DebugScopingInfo
  // (rootEnvReg_, functionBodyScope, layout.genScopeID), and statement = 0
  // (so async interrupts inspect root bindings, line breakpoints bind to
  // outer's prologue on multi-line functions or L_case0 on inner-column
  // breakpoints, and stepping into .next() skips L_dispatch!).
  LoadFromEnv genScratchReg_, rootEnvReg_, $resumeIdx
  UIntSwitchImm genScratchReg_, default=L_throwExecuting, min=0, max=M, targets=[L_case0..L_M]

L_throwExecuting:  // explicitLoc = getFuncSourceRange().Start (for stack trace; AFTER L_dispatch)
  ThrowTypeError "Generator functions may not be called on executing generators"

L_transferDispatch:  // emitted iff !transferTargets_.empty() (§8.2)
  LoadFromEnv genScratchReg_, rootEnvReg_, $handoffVal
  UIntSwitchImm genScratchReg_, default=L_throwExecuting, min=0, max=T-1, targets=[targetOff_0..targetOff_{T-1}]
```

### 6.3 `makeIterResult(valReg, done)` Helper
- Uses `modCtx_.bm.appendObjectLiteralBuffer(...)` (`Bytecode.h:630-641`, `DirectFuncEmitter-expr.cpp:3335-3344, 3387-3392`) to cache `{shapeIdx, valOff}` for `{value: undefined, done: false}` and `{value: undefined, done: true}` on `DirectFuncEmitter` (cleared in `resetForAttempt()` so normal→wide retries never reuse truncated buffers).
- Emits `NewObjectWithBuffer` or `NewObjectWithBufferLong` (when `shapeIdx > UINT16_MAX || valOff > UINT16_MAX`), followed by **`PutOwnBySlotIdx(objReg, valReg, 0)`** (`BytecodeList.def:406-412`).

---

## 7. Yield / Await Emission & Exact Spill/Reload Protocol

### 7.1 `emitYieldPoint(uint32_t yieldValReg, bool yieldValOwnedTemp, bool isDelegated, YieldResumeMode mode)`
- **Precondition:** `yieldValReg` remains allocated and live through the entire suspension sequence; `yieldValOwnedTemp` is `true` **only** when `yieldValReg` is a releasable temp from `allocTemp()` (never a fixed register like `this` or an immutable `constPrologue_` register, `DirectFuncEmitter.cpp:2945-2962`).
- **Live spill list:** `spillRegs = sort_unique(liveTempRegs_ ∪ activeFixedRegs_) \ (yieldValOwnedTemp ? {yieldValReg} : {})`.
  - Update `maxSpillSlots_ = std::max<uint32_t>(maxSpillSlots_, spillRegs.size())`.
- **Suspend sequence (retains the `yield`/`await`'s own source location, `statementCount_`, and active scope — NOT inside `ScopedSyntheticGenCode`, since active environment registers remain valid until `Ret` and cached-constant yields like a second `yield 1` or `await 0` in a loop emit no operand instructions and rely on the suspend sequence for line breakpoints!):**
  1. For `i = 0 .. spillRegs.size() - 1`: `emitStoreToEnv(rootEnvReg_, layout.spillBaseSlot + i, spillRegs[i])`.
  2. Allocate `uint32_t resumeIdx = genResumeLabels_.size()` (`>= 1`, since index `0` is `L_case0`) and append a fresh `DirectLabel resumeLabel`.
  3. Store `resumeIdx` → `genEnv[$resumeIdx]` and `1 (SuspendedYield)` → `genEnv[$state]` (using `genScratchReg_`, never colliding with `yieldValReg`).
  4. If `isDelegated`: `emitRet(yieldValReg)`.
     Else: `makeIterResult(yieldValReg, /* done */ false)` → `emitRet(resObj)`.
- **Resume sequence (`bindLabel(resumeLabel)` inside `ScopedSyntheticGenCode` with `hasRootEnvPublished_ = false`):**
  1. If `yieldValOwnedTemp`: call `freeTemp(yieldValReg)` **now** (dead on resume path).
  2. For `i = 0 .. spillRegs.size() - 1`: `emitLoadFromEnv(spillRegs[i], rootEnvReg_, layout.spillBaseSlot + i)`.
  3. Exit `ScopedSyntheticGenCode`: restore full coherent debugger scoping tuple `(savedEnvReg, savedLexScope, savedDirectScopeID)` + `hasRootEnvPublished_ = true` + `recordScopeTransitionDebugLoc()`.
  4. If `mode == YieldResumeMode::RawAction`: fall through to `genYieldStarExpr` with `actionReg_` and `valueReg_` live.
  5. If `mode == YieldResumeMode::Standard`:
     - `JStrictNotEqual L_notThrow, actionReg_, 1` → `emitThrow(valueReg_)` *(inside active native HBC `[tryStart, tryEnd)` range!)*.
     - `bindLabel(L_notThrow)` → `JStrictNotEqual L_next, actionReg_, 2` → `emitStoreToEnv(rootEnvReg_, $handoffVal, valueReg_)` → `emitJmpTo(*surroundingTry_->genReturnTarget)`.
     - `bindLabel(L_next)` → copy `valueReg_` into a fresh `chooseDst(dstReg, dstIsTemp)` register (never leaving the result in `valueReg_`, which a subsequent `yield` overwrites).

**Code-size bound:** Each suspension point `y` emits two environment accesses per spilled register (plus bounded wide-mode scratch `MovLong` adaptation when any register `>= 256`, `DirectFuncEmitter.cpp:4138-4148, 4198-4203, 4322-4340`), giving **`O(N + Σ_y live(y))`** total spill/reload size across all suspension points (including statement-level yields inside nested loops, multi-yield expressions like `f(yield 1, ..., yield K)`, and implicit awaits inside `for-await-of` / `AsyncIteratorClose`).

---

## 8. Unified Single-Body Cleanup State Machine (`try/finally`, `for-of`, `for-await-of`, `ArrayPattern`)

### 8.1 Native HBC Ranges for `try / catch`
`try / catch` (no finalizer) uses ordinary native HBC exception ranges inside `GeneratorInner`:
- `thisTry.cleanupDepth = thisTry.outer->cleanupDepth` (catch-only entries do NOT increment `cleanupDepth` and allocate no `(finKind, finVal)` slots).
- `thisTry.genReturnTarget = thisTry.outer->genReturnTarget`.
- Throws propagate via native HBC `ExceptionHandlerTable`, so intervening `try/catch` blocks remain effective.

### 8.2 Single-Body Cleanup + Constant-Size Global Transfer Routing (`O(N)` Code Size)
Every cleanup-bearing construct `T` inside `GeneratorInner` (`try/finally`, `for-of`, `for-await-of`, `ArrayPattern`) gets:
- `T.cleanupDepth = T.parentCleanup ? T.parentCleanup->cleanupDepth + 1 : 1` (skipping catch-only entries),
- Private completion slots `(finKind_T, finVal_T)` in `genEnv` (pre-allocated in `DirectGeneratorLayout`):
  - `0 = Normal`, `1 = Throw` (`finVal_T` = caught exception), `2 = Return` (`finVal_T` = return value), `3 + transferID = Jump` (`finVal_T` = `targetCleanupDepth`).
- One `DirectLabel finBodyLabel` and one `DirectLabel genReturnLabel` (`T.genReturnTarget = &T.genReturnLabel`).
- One function-wide transfer registry `transferTargets_`: maps each distinct `(targetNode, bool isContinue)` crossed by a `break`/`continue` to a unique `uint32_t transferID` and stores its resolved body offset once its destination label is bound (never storing dangling `DirectLabel *` pointers past `ScopedLabel`!).
  - **Same-loop `continue` vs. `break` rule:**
    - For a closing loop `L` (`for-of`, `for-await-of`) at `cleanupDepth = d`:
      - `(L, isContinue = true)` records `targetCleanupDepth = d` (inner cleanups at depth `> d` run, see `parentCleanupDepth (d) == targetCleanupDepth (d)`, and jump straight to `L_transferDispatch`, **bypassing `L`'s iterator close**!).
      - `(L, isContinue = false)` records `targetCleanupDepth = d - 1` (propagation enters `L`'s cleanup at depth `d`, runs iterator close, then jumps to `L.exitLabel`!).
    - For any non-closing loop, labeled statement, or **`SwitchStatement`** (`SemanticResolver.cpp:549`, `DirectFuncEmitter-stmt.cpp:1011` — break only, publishing its `exitLabel` offset into `transferTargets_`), `break` (and `continue` where applicable) records `targetCleanupDepth = enclosingCleanupDepthAt(node)`.
  - **`AsyncBreakCheck` on backward routed transfers:** When `emitAsyncBreakCheck_` is enabled, every `isContinue == true` destination registered in `transferTargets_` points to a destination trampoline right at the loop's `continue` target (with the loop's active environment and exception scope established) that emits **`emitAsyncBreakCheck()`** before jumping to `continueTarget`, ensuring `while (true) { try { continue; } finally {} }` can always be interrupted or timed out!

### 8.3 Canonical Cleanup Entry State & Construct-Specific Cleanup Body
1. **Canonical `CleanupEntryState`:** Captured in `enterTry(T)` before entering `T`'s protected region: `{savedLexScope, savedDirectScopeID, savedEnvReg, savedEnvDepth, savedEnvStack}`. On every predecessor entering `T` (normal fallthrough, `catchLabel`, `genReturnLabel`, and every `break`/`continue`), merge `curTdzState_` into `T.finEntryTdz` via `joinTdzState` + `degradeUninitToMaybeInit`.
2. **Predecessors into `T.finBodyLabel`:**
   - **Normal exit from `try/finally`:** `finKind_T = 0; Jmp T.finBodyLabel`.
   - **Loop fallthrough/exhaustion (`for-of` / `for-await-of`):** bypasses `T.finBodyLabel` completely.
   - **`ArrayPattern` normal completion:** branches to `T.finBodyLabel` with `finKind_T = 0` ONLY when unfinished (`iterReg !== undefined` via `JmpUndefined`, since `IteratorNext` sets `iterReg = undefined` on exhaustion).
   - **`T.catchLabel`:** `Catch ex; finKind_T = 1; finVal_T = ex; Jmp T.finBodyLabel`.
   - **`T.genReturnLabel`:** `LoadFromEnv genScratchReg_, rootEnvReg_, $handoffVal; finKind_T = 2; finVal_T = genScratchReg_; Jmp T.finBodyLabel` (consumes `$handoffVal` immediately before any suspending code runs).
   - **`break`/`continue` crossing `T`:** find `innermostCleanup` (walking `surroundingTry_`, skipping catch-only entries, stopping at `targetCleanupDepth`): if none, direct `emitJmpTo(targetLabel)`; else store `finKind = 3 + transferID`, `finVal = targetCleanupDepth`, `Jmp innermostCleanup->finBodyLabel`.
   - **`genReturnStatement` inside `GeneratorInner`:** evaluate `ret->_argument` (or `undefined`) into `resReg`, store into `genEnv[$handoffVal]`, `Jmp *surroundingTry_->genReturnTarget`.
3. **Emitting `T.finBodyLabel` (strictly OUTSIDE `T`'s exception range, INSIDE `T.outer`'s exception range):**
   - Restore canonical `CleanupEntryState` (`curLexScope_`, `curDirectScopeID_`, `curEnvReg_`, `curEnvDepth_`, `envStack_`, `curTdzState_ = T.finEntryTdz`) and call `recordScopeTransitionDebugLoc()` before emitting any instruction.
   - **For `try / finally`:** emit `genStatement(tryStmt->_finalizer)` **once**.
   - **For sync `for-of`:** branch on `finKind_T == 1 (Throw)` → native `emitIteratorClose(iterReg, /* ignoreInnerException */ true)` vs native `emitIteratorClose(iterReg, /* ignoreInnerException */ false)` (uniform across both suspending and non-suspending loops, matching IRGen and non-generator DirectBCGen!).
   - **For sync `ArrayPattern`:** FIRST guard **EVERY** completion kind (`Normal`, `Throw`, `Return`, and `Jump`!) with `JmpUndefined L_skipClose, iterReg` (matching `emitGuardedIteratorClose`, `DirectFuncEmitter.cpp:5001-5008`, since `IteratorNext` sets `iterReg = undefined` on exhaustion!). When defined, branch on `finKind_T == 1 (Throw)` → native `emitIteratorClose(iterReg, true)` vs native `emitIteratorClose(iterReg, false)`.
   - **For `for-await-of`:** branch on `finKind_T == 1 (Throw)`:
     - If `Throw (1)`: **`emitAsyncIteratorCloseSlow(iterReg, /* ignoreInnerException */ true)`** (inside an inner `try/catch` that swallows any error while `finVal_T` preserves the original exception in `genEnv`: calls `returnMethod = HermesBuiltin_getMethod(iterReg, "return")`; **if `returnMethod === undefined`, skips calling and awaiting and finishes closing immediately**; otherwise calls `returnMethod.call(iterReg)` and awaits via `emitAwaitInternal(...)`).
     - Else (`Return` / `Jump`): **`emitAsyncIteratorCloseSlow(iterReg, /* ignoreInnerException */ false)`** (calls `returnMethod = HermesBuiltin_getMethod(iterReg, "return")`; **if `returnMethod === undefined`, completes closing immediately with no call and no extra await**, matching `ESTreeIRGen.cpp:933-942`; otherwise calls `returnMethod.call(iterReg)`, awaits via `emitAwaitInternal(...)`, validates with `EnsureObject(..., "iterator.return() did not return an object")`, and lets any close error/rejection propagate!).
   - *(Note: `emitIteratorCloseSlow(iterReg, ignoreInnerException)` is still used by `yield*` (§9.2), where it calls `HermesBuiltin_getMethod(iterReg, "return")` and skips the call immediately when `returnMethod === undefined`.)*
4. **Constant-size exit dispatch after `T.finBodyLabel`:**
   - `finKind_T == 0 (Normal)` → `Jmp afterTry_T`
   - `finKind_T == 1 (Throw)` → `LoadFromEnv ex, rootEnvReg_, finVal_T; emitThrow(ex)`
   - `finKind_T == 2 (Return)` → `LoadFromEnv genScratchReg_, rootEnvReg_, finVal_T; StoreToEnv rootEnvReg_, $handoffVal, genScratchReg_; Jmp *T.outer->genReturnTarget`
   - `finKind_T >= 3 (Jump(transferID))`:
     - If `T.parentCleanup != nullptr` and `finVal_T < T.parentCleanup->cleanupDepth`: copy `(finKind_T, finVal_T)` → `(finKind_parent, finVal_parent)` and `Jmp T.parentCleanup->finBodyLabel`.
     - Else: `tid = finKind_T - 3; StoreToEnv rootEnvReg_, $handoffVal, tid; Jmp L_transferDispatch` (uses `genScratchReg_`, leaving all destination loop temps intact!).

---

## 9. Iterators, `yield*`, and `for-await-of`

### 9.1 Native `IteratorBegin` / `IteratorNext` / `IteratorClose` for Sync `for-of` & `ArrayPattern` Inside `GeneratorInner`
All sync `for-of` and `ArrayPattern` constructs inside `GeneratorInner` (both suspending and non-suspending) use DirectBCGen's native **`IteratorBegin` / `IteratorNext` / `IteratorClose`** opcodes — matching IRGen (`ESTreeIRGen-stmt.cpp:916-926`, `ESTreeIRGen.cpp:975-985`) and non-generator DirectBCGen with zero performance regression on array iteration (including `for (const x of arr) await f(x)`):
- `iterReg` and `sourceOrNextReg` hold ordinary `HermesValue`s (`allocTemp()`), so §7's standard spill/reload protocol preserves them across any `yield`/`await` suspension inside the head LHS, destructuring defaults, or loop body.
- `IteratorNext` executes **outside** the loop/pattern's own close handler (preserving exact unprotected step spans), sets `iterReg = undefined` on exhaustion (`Interpreter-slowpaths.cpp:379, 444`), and skips calling `next()` once already exhausted (`:413-415`).
- Closing routes through §8.3's unified cleanup body using native `emitIteratorClose(iterReg, finKind_T == 1)` (always guarded by `JmpUndefined L_skipClose, iterReg` for `ArrayPattern`, matching `emitGuardedIteratorClose` at `DirectFuncEmitter.cpp:5001-5008`).
- *(The pre-existing VM-wide `%ArrayIteratorPrototype%` mutation trade-off in `IteratorBegin`/`IteratorNext`/`IteratorClose` is shared across IRGen, DirectBCGen, and non-generator loops alike — see §12.6 and `dz` issue `01a2a5a8-d486-7bc7-9cea-a4bd2a01efde`.)*

### 9.2 `yield* expr` (`genYieldStarExpr`)
Implements ES2023 §15.5.5 using `YieldResumeMode::RawAction` with **one shared `L_doDelegatedYield` suspension point** (1 `UIntSwitchImm` slot total):
1. Acquire `{iterator, nextMethod}` via the slow JS iterator protocol into `allocTemp()` registers: load intrinsic `Symbol.iterator` via `emitGetBuiltinClosure(symReg, BuiltinMethod::globalThis_Symbol)` + `GetById(symReg, "iterator")` (matching `ESTreeIRGen.cpp:798-802` so mutating `globalThis.Symbol = undefined` cannot break `yield*`), call `HermesBuiltin_getMethod(exprReg, symIterReg)` + call + `EnsureObject` + cache `nextMethod = iterator.next`; initialize `receivedReg = undefined`, `resultReg`.
2. `L_callNext`: call `innerResult = nextMethod.call(iterator, receivedReg)` (passing 1 argument `receivedReg`, ES2023 §15.5.5 step 7.a.i); `EnsureObject(innerResult, "iterator.next() did not return an object")`; if `innerResult.done` → `resultReg = innerResult; Jmp L_exit`; else → `Jmp L_doDelegatedYield`.
3. `L_doDelegatedYield`: `emitYieldPoint(innerResult, /* yieldValOwnedTemp */ false, /* isDelegated */ true, YieldResumeMode::RawAction)` → falls into `L_resume`:
   - `Action::Next (0)`: `receivedReg = valueReg_; Jmp L_callNext`.
   - `Action::Throw (1)`: `throwMethod = HermesBuiltin_getMethod(iterator, "throw")`; if `undefined` → `emitIteratorCloseSlow(iterator, false)` + `ThrowTypeError("yield* delegate must have a .throw() method")`; else `innerResult = throwMethod.call(iterator, valueReg_)` + `EnsureObject` + if `done` → `resultReg = innerResult; Jmp L_exit`, else → `Jmp L_doDelegatedYield`.
   - `Action::Return (2)`: `returnMethod = HermesBuiltin_getMethod(iterator, "return")`; if `undefined` → `StoreToEnv $handoffVal, valueReg_; Jmp *surroundingTry_->genReturnTarget`; else `innerResult = returnMethod.call(iterator, valueReg_)` + `EnsureObject` + if `done` → `StoreToEnv $handoffVal, innerResult.value; Jmp *surroundingTry_->genReturnTarget`, else → `Jmp L_doDelegatedYield`.
4. `L_exit`: load `resultReg.value`, free temps, return value.

### 9.3 `for await (lhs of rhs)` (`genAsyncForOfStatement`)
1. `needsOverloadYield = !isFromAsyncFunction_`.
2. Emit head `ForInOfEnv` and `emitScopeDeclarations(loop->getScope())` **before** evaluating `rhs` (matching `DirectFuncEmitter-stmt.cpp:814-835`: `let x = [1]; for await (let x of x) {}` raises a compile-time TDZ error by default under `-Xenable-tdz` per `DirectFuncEmitter.cpp:2903-2920`, or rejects with runtime `ReferenceError` under `-test262`), then pop head env before stepping.
3. Obtain async iterator via `emitGetBuiltinClosure(fn, HermesBuiltin_makeAsyncIterator)` + `emitCallSequenceVals(iterReg, fn, undef, {rhsVal})`; cache `nextMethodReg = iterReg.next`.
4. `getNextLabel`: call `rawNext = nextMethodReg.call(iterReg)` (zero args); await via `emitAwaitInternal(rawNext)` (wrapping with `GetBuiltinClosure(HermesBuiltin_awaitAsyncGenerator)` when `needsOverloadYield`); **then** validate **`EnsureObject(nextResult, "iterator.next() did not return an object")`** (normative per ES2023 §14.7.5.6 step 5.e — intentionally fixing `ESTreeIRGen.cpp:846-853`, which validated pre-await).
5. Check `nextResult.done`; if truthy → `Jmp exitLabel`.
6. **Read `nextVal = nextResult.value` BEFORE entering `forAwaitTry`** (matching `ESTreeIRGen-stmt.cpp:1042-1044` so a throwing `.value` getter on the async iterator result propagates without calling `xs.return()`!).
7. **Enter `forAwaitTry` with the canonical enclosing environment**, THEN inside the protected region:
   - Create per-iteration sibling `ForInOfEnv` (`emitCreateInnerLoopEnv`), push active env, **run `emitScopeDeclarations(loopScope)`** (initializing per-iteration `let`/`const` bindings to `Empty` under TDZ, matching `DirectFuncEmitter-stmt.cpp:870-887`, so `for await (let [x=(()=>x)()] of [[]]) {}` rejects with `ReferenceError`!),
   - Assign `lhs = nextVal`, emit body,
   - Pop per-iteration env (restoring canonical enclosing scope) and `leaveTry(forAwaitTry)`, `Jmp getNextLabel`.
   - `forAwaitTry` uses §8.3's `emitAsyncIteratorCloseSlow` (skipping close when `GetMethod("return")` returns `undefined`, and with `targetCleanupDepth` set so same-loop `continue` bypasses close while `break`/`return`/`throw` closes asynchronously).

---

## 10. Debugger (`-Xg3`), Local `eval()`, and `isDirectBCFunctionSupported`

### 10.1 Debugger Frame `eval()` & `arguments` Capture
- Update `DirectFuncEmitter.cpp:542-566` so **every `GeneratorInner`** persists `thisSlot`, `newTargetSlot`, and `argumentsSlot` on `DirectFunctionMeta::capturedState`, ensuring `generateBytecodeModuleForEvalDirect` (`DirectBCGen.cpp:1363`) reads the logical generator frame's `this`, `arguments`, and `new.target` instead of `innerFunc` and `(action, value)`.
- Under `debugMode_` (`-Xg3`):
  - **Non-arrow** `GeneratorOuter` and **non-arrow** `AsyncOuter` always allocate and populate their own `$this` and `$arguments` in `genEnv` (even without syntactic references). **Arrow `AsyncOuter` (`async () =>`) NEVER allocates its own `$this` or `$arguments`** — it preserves and forwards `incomingCapturedState` from its enclosing scope.
  - Any non-arrow function (including class constructors and non-arrow `GeneratorOuter`/`AsyncOuter`) with `semInfo_->containsArrowFunctions` allocates and populates `argumentsSlot` under `debugMode_` (`DirectFuncEmitter.cpp:1500-1508, 1523-1531, 1941-1949`) and forwards `argumentsSlot` through intervening arrows — so `function f() { return async () => { await 0; debugger; }; } f.call({x:7}, 42)()` evaluates `[this.x, arguments[0]]` → `[7, 42]`.

### 10.2 Synthetic Debug Locations & Reload Scoping (`ScopedSyntheticGenCode`)
- Add RAII `ScopedSyntheticGenCode` setting `inSyntheticGenCode_ = true`, `curLoc_ = SMLoc{}`, and `hasRootEnvPublished_ = false` across synthetic entry dispatch, **resume-reload** sequences (not suspend sequences, which keep the `yield`/`await`'s own location, statement ID, and active scope so cached-constant `yield 1`/`await 0` breakpoints fire before suspension), and all post-body cold blocks:
  - While `inSyntheticGenCode_` is true: `bindLabel` passes `forceValid = false`, `recordDebugLoc` emits `line=0` gaps (`llvh::None` scoping) without substituting `getFuncSourceRange().Start` (`DirectFuncEmitter.cpp:4091`).
  - Because `outer`'s `StagedDebugData` is staged **before** `inner`'s (`outerFuncID < innerFuncID`, §3) and every instruction before `L_case0` is strictly non-throwing (`kDbgNone`, §6.2):
    - Multi-line header-line breakpoints (e.g. `function* g(a) {\n  yield a;\n}`) bind to `outer`'s prologue (`DebugInfo.cpp:103-116`), never to `inner`'s dead `L_throwExecuting` or `L_dispatch`.
    - Single-line breakpoints on `function* g(){yield 1}` or `function* g(){for(let i=0;i<2;i++){yield i;debugger}}` bind to `outer` (on line-only) or `L_case0` (on column inside body), never to synthetic entry or cold exits.
  - The function-entry `AsyncBreakCheck` at the top of `L_dispatch` (physically after `L_bodyEnd` and before `L_throwExecuting`, or at `L_case0` when `!layout.hasSuspensions`) AND the cold-block `Throw` instructions in `L_uncaught`, `L_completed`, `L_suspendedStartAbrupt`, and `L_throwExecuting` are explicit exceptions to `ScopedSyntheticGenCode`'s `line=0` suppression: each emits valid `explicitLoc = getFuncSourceRange().Start`, coherent root `DebugScopingInfo` `(rootEnvReg_, semInfo_->getFunctionBodyScope(), layout.genScopeID)`, and **`statement = 0`**. Thus `DebugInfo.cpp:250-280` serializes a real `envIdx` for async debugger interrupts and `pauseOnThrow uncaught` pauses (preventing the `Debugger.cpp:367-369` assert when stepping from `L_uncaught`'s rethrow!), `Debugger.cpp:455-466` skips them during ordinary stepping into `.next()`, and `DebugInfo.cpp:100` still binds header-line breakpoints to `outer`'s prologue (staged before `inner`) and body-column breakpoints to `L_case0`.
  - Immediately after each resume reload loop, restore the full coherent `(curEnvReg_, curLexScope_, curDirectScopeID_)` tuple + `hasRootEnvPublished_ = true` + `recordScopeTransitionDebugLoc()`.

### 10.3 Removing IR Fallback Triggers & Updating Existing Rollback Tests
- Remove `hasDirectBCUnsupported = true` for `isGenerator`/`isAsync` in `lib/Sema/SemanticResolver.cpp:1810-1812`.
- Allow `ESTree::isGenerator(fn)`, `ESTree::isAsync(fn)`, `YieldExpression`, `AwaitExpression`, and `ForOfStatement._await` in `isDirectBCFunctionSupported` (`DirectBCGen.cpp:1050-1193`).
- Keep existing `SemanticResolver` `!astContext_.isGeneratorEnabled()` diagnostics (`D140571382`) active.
- **Update existing IR-bridge & rollback tests so coverage is never silently lost:**
  - `unittests/BCGen/DirectInfraTest.cpp:1398-1517` (uses two eager `async` children to trigger `setFailOnFallbackRootIndexForTest(1)`): replace reliance on `async` fallback with an explicit test-only forced-fallback hook (or deterministic Direct staging failure injection) while preserving all function-ID reuse, `stagedDebugData`, and `stagedFunctionSources` rollback assertions.
  - `test/BCGen/HBC/Direct/{ir-fallback-bridge.js,classes-lazy-and-fallback.js,lazy-direct.js}` (which use anonymous `function*` and `async () =>` nodes to force IR fallback while `buildDirectIRBridge` remains in-tree under Non-Goals): add a debug/test-only mode flag (e.g. `-Xdirect-force-fallback-generators` checked directly inside `isDirectBCFunctionSupported`, so `objectNeedsHomeObject` at `DirectFuncEmitter.cpp:187` and anonymous functions at `ir-fallback-bridge.js:40, 53, 58` are all covered consistently!) so IR-bridge lit coverage remains live until the IR removal follow-up removes `buildDirectIRBridge`.

---

## 11. Verification & Test Plan

Every test below must fail (or fall back to IR) before this feature and pass natively under DirectBCGen with **zero IR fallback reservations**:

1. **Zero-fallback proof (`unittests/BCGen/DirectInfraTest.cpp`):**
   - Add a mandatory `DirectBatchStats::fallbackReservations` counter asserted `== 0`, AND (under `#ifndef NDEBUG`) run with `setFailOnFallbackRootIndexForTest(0)` (`DirectBCGen.h:131-139`, `DirectInfraTest.cpp:1464-1466`), compiling and executing `function*`, `async function`, `async () =>`, `async function*`, and `for await` in **both** eager mode and `-lazy` mode (calling every lazy function without `-dump-bytecode`, which disables lazy compilation).
2. **New lit test `test/BCGen/HBC/Direct/generators.js`** (`-Od -eager`, `-Od -lazy`, `-Od -Xes6-block-scoping -Xenable-tdz -test262` for runtime TDZ tests, plus separate `-Od -Xes6-block-scoping -Xenable-tdz` for non-`Uninit` TDZ checks, `-Od -Xg3`, and separate `-Od -emit-async-break-check`):
   - Lifecycle: `SuspendedStart` `.next/.throw/.return`; **two consecutive caught re-entries** (`try{it.next()}catch{} try{it.next()}catch(e){yield e instanceof TypeError}`); `Completed` `.next/.throw/.return`; zero-suspension `function* h(){return 3}` alongside `function* g(){yield 1;return 2}`; lazy `({ *m(){ 'show source'; yield 1 } }).m.toString()` preserving `*m` source range.
   - Call-time declaration instantiation: `let set; function* g(a=1,b=(set=x=>a=x)){var a;yield a}; const it=g(); set(9); it.next()` → `{value:1,done:false}`; TDZ `function* g(){yield x;let x=1}` (under `-test262` for runtime `ReferenceError`, plus non-`test262` compile-error check) and `function* g(a = 1){ yield a; }` (asserting no redundant `ThrowIfEmpty` from `initialBodyTdz`); non-simple sloppy `arguments.callee` throws `TypeError`; `arguments.length`, `arguments[i]`, and `f.apply(x, arguments)` read outer arguments.
   - Native `for-of` / `ArrayPattern` iterators across suspension: `for (out[yield "k"] of xs) {}` with custom iterable `.return()` invoked on `.return()`; `function* g(xs){let [x=yield 1]=xs}` with exhausted custom iterator (`done:true` on step 1) + `.return(2)` (does NOT call `xs.return()`); exhausted multi-element destructuring `let [a = yield 1, b = 2] = xs` where `next()` returns `{done:true,get value(){throw 43}}` on call 1 and throws on call 2 (invokes `next()` once, yields `1`, returns `2`); `async function f(xs){ const [a, b] = await Promise.all(xs); for (const x of a) await use(x); }` verified via `-dump-bytecode` to emit fast `IteratorBegin`/`IteratorNext`/`IteratorClose`; `async function f(){ const [a, b] = [1]; }` (exhausted short array pattern must NOT throw `TypeError`); `function* g(){ for (const x of [1]) return x; }` with `Object.prototype.return` defined (must NOT box numeric iterator); plus `return`, `break`, and `throw` out of `for-of` inside `function*`/`async`.
   - Expression & loop spilling: `f(yield 1, ..., yield K)` scaling check; `K` nested `for-of` loops with `yield`; `class extends (yield Base) { [yield "k"]() {} }`; capturing `for (let i = 0; i < (yield); i++) fns.push(() => i)` (`ForBodyEnv` outer header env + `ForScopedEnv`).
   - Unified cleanup state machine: `try{return 1}finally{L:try{yield 0}finally{break L}}` + `it.return(2)` → `{value:1,done:true}`; **`switch` break across `try/finally`** (`function* g(x){ switch(x){ case 1: try { break; } finally { yield 1; } } return 2; }`); `K` nested labels × `K` nested `try/finally` (linear size); `function* g(xs){for(const x of xs){try{continue}finally{yield x}}}` (live iterator preserved across `L_transferDispatch`); `function* g(){while(true){try{continue}finally{}}}` verifying `AsyncBreakCheck` on routed backward continue; nested capturing loops with labeled break through `finally{yield ()=>i}` + throw through the same cleanup.
   - `yield*`: 1-arg `next(received)`, `.throw()` with/without delegate `.throw()`, `.return()` with `done:false` vs `done:true`, delegated object identity preservation, and **`globalThis.Symbol = undefined; function* g(){ yield* [1]; } g().next()`** verifying intrinsic `GetBuiltinClosure(globalThis_Symbol)`.
   - **Four targeted wide-mode tests:** (a) wide env slots (>255 user decls), (b) >256 simultaneous live temps across a `yield`, (c) fixed capturing-loop registers crossing wide mode, (d) outer-only wide-mode retry via 260 independently materialized call results (`a = f(h(), h(), ..., h())`) while inner yields `{a:1}`, asserting normal→wide retry occurred on `outer` AND inner's buffered `{value, done}` literals decode cleanly.
   - Slot-limit error test: verify `> 65536` generator env slots emits `"Error encoding bytecode"` cleanly through `SourceErrorManager`.
3. **New JIT lit test `test/jit/direct-generators.js`** (`// REQUIRES: jit, direct_bcgen`):
   - Runs `-Od -Xjit=force -Xdump-jitcode=2` (`include/hermes/VM/RuntimeFlags.h:271-277`, `VM/JIT/{x86-64,arm64}/JIT.h:24-28`, `JitCompiler.cpp:712-718`) confirming that the synthetic inner functions of `function*`, `async function`, and `for await` compile natively under x86_64 and arm64 JITs (kept separate from `generators.js` so non-JIT builds still run all non-JIT generator tests).
4. **New lit test `test/BCGen/HBC/Direct/async-functions.js`:**
   - `async function`, `async () =>`, `async () => super()` in derived constructors, async class/object methods, async parameter default throwing → rejects returned Promise, `async function f(a, b, ...rest)` capturing `rest` via `emitBuiltinCallVals`.
   - `for await`: head-scope TDZ (`let x = [1]; for await (let x of x) {}` under `-test262` for runtime `ReferenceError`, plus default compile-error check), per-iteration TDZ (`for await (let [x=(()=>x)()] of [[]]) {}`), throwing `.value` getter on async iterator result NOT calling `xs.return()` (`[42, false]`), absent/nullish `.return` method on `for await (const x of xs) return x` fulfilling with `x` without `TypeError`, same-loop `continue` (`outer: for await (const x of xs) { try { continue outer } finally { await 0 } }`), post-await `EnsureObject` on primitive raw results & promises fulfilling to primitives + microtask order, throw vs return close error precedence (`throw 1` with `xs.return()` rejecting `2` → `1` wins; `return 1` with `xs.return()` rejecting `2` → `2` wins).
   - Eager, lazy, and residual `async function*` parity with IRGen (`Object.getPrototypeOf(g)` / `hasOwnProperty("prototype")` before and after lazy compilation; `function f(x = async function*(){yield 1}){return x}`).
5. **Debugger `-Xg3` lit test `test/BCGen/HBC/Direct/generator-debugger.js` (plus C++ `DebuggerTest` for async interrupt & `pauseOnThrow uncaught`):**
   - **Multi-line header-line breakpoint** on `var pad;\nfunction* g(a) {\n  yield a;\n}\ng(1).next();` (and parameterless multi-line `async function`), verifying the breakpoint on line 2 resolves specifically to `outer`'s prologue and fires on `g(1)`.
   - **Single-line breakpoint** on `function* g(){yield 1}` and `function* g(){for(let i=0;i<2;i++){yield i;debugger}}`: verifying line-only breakpoint binds specifically to `outer`'s prologue, body-column breakpoint binds specifically to `L_case0`, and `i` is inspectable on resume; plus stepping into **both initial and subsequent `.next()` calls** on `function* g(a){yield 0;yield a}` under `-Xg3` verifying stepping lands directly on the user statement (skipping `L_dispatch`'s `statement = 0` `AsyncBreakCheck`) and `test/debugger/step-in-async.js` passing under `-Od -Xg3`.
   - **Cached-constant `yield`/`await` breakpoint** on line 3 of `function* g() {\n  yield 1;\n  yield 1;\n}` (and `await 0` in a loop) under `-Xg3`: verifying the breakpoint fires on the second `.next()` (before suspending on the second `yield 1`, not one resume late).
   - **`pauseOnThrow uncaught` + `step`** on `function* g(){ yield 1; throw 2; }` (stopping at `L_uncaught`'s rethrow, verifying valid nonzero source location + root scope evaluation, and stepping cleanly without hitting `Debugger.cpp:367-369` assert).
   - Asynchronous debugger interrupt (`triggerAsyncPause`) while resuming `function* g(a){yield 0;yield a}` with `g(42)` stopping at `L_dispatch`'s `AsyncBreakCheck`, verifying valid nonzero source location and frame evaluation of `a === 42`.
   - Debugger frame `eval` inside resumed non-arrow `function* g(a){yield 0;debugger}` (`g.call({x:7}, 42)`) evaluating `[this.x, arguments[0], arguments.length]` → `[7, 42, 1]`.
   - Debugger frame `eval` inside `function f(){return async()=>{await 0;debugger}} f.call({x:7}, 42)()` evaluating `[this.x, arguments[0]]` → `[7, 42]`.
6. **Full suites & performance gates:**
   - `buck2 test fbsource//xplat/static_h:HermesUnitTests` + `buck2 run fbsource//xplat/static_h:lit`
   - `testsuite_tests_direct` & `testsuite_tests_direct_lazy` (`test262`, `mjsunit`, `CVEs`, `esprima`, `flow`), auditing `utils/testsuite/skiplist.json` to ensure no newly passing tests stay unnecessarily skipped while documenting IRGen-shared exclusions.
   - Release Callgrind CPU instruction count and `.text` binary-size check confirming zero regression on **both** non-generator code **and** `for-of` / `ArrayPattern` array iteration (both suspending and non-suspending) inside `async` and generator functions compared against the existing IR fallback.

---

## 12. Known Pre-existing Hermes Limitations (Out of Scope — Shared with IRGen)

The following defects exist in Hermes's shared AST transform, JS builtins, or VM today and affect IRGen and DirectBCGen identically. None of them causes an IR fallback in DirectBCGen; fixing them belongs in separate runtime/AST follow-up specs rather than this DirectBCGen emitter design:

1. **Mapped sloppy `arguments` (`lib/VM/JSArray.cpp:433-494`, `lib/VM/Interpreter.cpp:177-194`):** Hermes VM does not alias sloppy simple parameters with `arguments[i]` in any function (neither IRGen nor DirectBCGen). Note: existing IRGen (`ESTreeIRGen-func.cpp:838-842`, `LowerGeneratorFunction.cpp:385-388`) and non-generator DirectBCGen (`DirectFuncEmitter.cpp:2157-2162`) select strict/loose arguments reification by function strictness alone; §5's `strictMode_ || !semInfo_->simpleParameterList` rule is a targeted DirectBCGen ES2023 improvement for non-simple generator/async parameters.
2. **Non-lexical runtime JS direct `eval()` (`lib/Sema/SemanticResolver.cpp:1188-1196`, `lib/VM/JSLib/eval.cpp:150-160`):** Runtime JS direct `eval()` runs in global scope across all of Hermes; lexical frame evaluation exists only in debugger eval (`compileEvalModule`).
3. **Mutable generator-prototype lookups in JS drivers (`lib/InternalJavaScript/02-AsyncFn.js:78-98, 156-169` & `04-AsyncIterator.js:172, 214, 252, 273`):** `spawnAsync` and `AsyncGenerator` invoke `.next`/`.throw`/`.return`/`.apply` via mutable prototype lookup rather than captured intrinsics.
4. **Async-iterator helper & kind-0 overload-yield defects (`lib/InternalJavaScript/04-AsyncIterator.js:22-106, 175-182`):** `_makeAsyncIterator` reads `Symbol.asyncIterator` twice, does not validate that the returned iterator is an object, re-reads `syncIterator.next`, and ignores non-callable `.return`; `AsyncGenerator.resume` forwards `"return"` into fulfilled kind-0 internal awaits (`await 0` inside `finally` after `.return()`).
5. **Pre-Sema `async function*` AST transform (`lib/AST/AsyncGenerator.cpp:47-231` & `lib/VM/Callable.cpp:146-166`):**
   - Eager `async function*` clears both `_async` and `_generator` on the transformed wrapper (`AsyncGenerator.cpp:58-67, 84-93`), so `DirectFuncEmitter.cpp:230-237` permits `new g()` and `Callable.cpp:146-159` creates an own `.prototype` (whereas a future non-constructible wrapper fix would lose `.prototype` unless `Callable.cpp` / VM `FuncKind` is extended to add `FuncKind::AsyncGenerator`).
   - Empty bodies skip `_wrapAsyncGenerator` (returning a sync generator); moving parameters out of the wrapper loses `g.length`; lazy stubs remain untransformed until reparsing (`HBC.cpp:170`, `FuncKind::Async`, matching IRGen).
   - The transform drops strict directive prologues (`"use strict"; yield this` with `call(null)`) and `isMethodDefinition`/`super` bindings, does not recurse into parameter initializers / nested `await` / arbitrary `yield` subexpressions, and does not lower `return expr` through an in-scope internal `await` before unwinding `try/catch`. All of these are pre-existing in Hermes IRGen (and reflected in `utils/testsuite/skiplist.json`).
6. **`IteratorBegin`/`IteratorNext`/`IteratorClose` array fast path ignores `%ArrayIteratorPrototype%` mutations (`lib/VM/Interpreter-slowpaths.cpp:331-410`, `lib/VM/Interpreter.cpp:3373-3395`, tracked in `dz` issue `01a2a5a8-d486-7bc7-9cea-a4bd2a01efde`):** When `arr[Symbol.iterator] === %Array.prototype.values%`, `IteratorBegin` uses a bare numeric index instead of an `%ArrayIterator%` object, so `IteratorNext` ignores patched `%ArrayIteratorPrototype%.next` and `IteratorClose` skips patched `%ArrayIteratorPrototype%.return` across all `for-of` and `ArrayPattern` loops in both IR and Direct modes (pinned by expected-to-fail tests `test/hermes/array-iterator-proto-mutation.js` and `test/BCGen/HBC/Direct/array-iterator-proto-mutation.js`). Fixing it belongs in the VM opcodes rather than in DirectBCGen alone.
