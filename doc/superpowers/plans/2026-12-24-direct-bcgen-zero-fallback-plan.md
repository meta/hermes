# Implementation Plan: Zero-Fallback DirectBCGen

**Date:** 2026-12-24
**Spec:** `doc/superpowers/specs/2026-12-24-direct-bcgen-zero-fallback-design.md` (`7f9b8a4d4244`)
**Base commit:** `fb93facada98` (`D140936503`)
**Build directories:**
- ASan + Debug + Debugger + JIT (`DIRECT_BCGEN=ON`): `/tmp/sh-s1-asan`
- Debug (`DIRECT_BCGEN=OFF`): `/tmp/sh-s1-off`
- Release (`DIRECT_BCGEN=ON` / `OFF`, compared against pinned `/tmp/s1_base_{on,off}_hermes`): `/tmp/sh-s1-base-on`, `/tmp/sh-s1-base-off`

---

## Task 1: Untyped `$SHBuiltin.*`, Iterative Long Chains, Prepass Failure Propagation, Dead-Branch/Accessor Parity, and `StripTS` Null-AST Fixes

**Goal:** Close every remaining DirectBCGen coverage and parity gap **before** deleting the Direct-to-IR fallback bridge so every new capability builds, routes natively through DirectBCGen, and passes tests on its own.

### Files Modified / Added
1. **`lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`**
   - Temporarily add `ESTree::NodeKind::SHBuiltin` to `kUnconditionallySupportedMask` (`:1119-1185`) so Task 1's `$SHBuiltin` tests genuinely compile via DirectBCGen before Task 2 deletes `isDirectBCFunctionSupported` (keeping `DirectGeneratorMode::ForceFallback` untouched for Task 1).
   - In `DirectTreeWalker::visit(ESTree::Node *node)` (`:153-202`), handle long `+`/`-` and `=` chains **BEFORE** the `!hotMask_.test(k)` early return (`:158-163`) so every walker — including masks that exclude `BinaryExpression`/`AssignmentExpression` — stays iterative:
     - **`BinaryExpressionNode` with `+`/`-` left spine** (`_operator->str() == "+" || "-"` and `_left` is a `BinaryExpressionNode` with `+`/`-`):
       1. Collect spine outermost→innermost into `llvh::SmallVector<ESTree::BinaryExpressionNode *, 32> spine` (via iterative `_left` walk, no `RecursionDepthTracker` decrement per link).
       2. If `hotMask_.test(BinaryExpression)`, invoke `onEnter(spine[i])` outermost→innermost (`i = 0..n-1`); stop immediately if `*stopFlag_` or `!onEnter` (recording `enteredCount`; a link rejected by `onEnter` prunes its entire subtree including all deeper spine links). If `!hotMask_.test(BinaryExpression)`, `enteredCount = spine.size()`.
       3. Only if `enteredCount == spine.size() && !*stopFlag_`, visit `spine.back()->_left` via `ESTree::visitESTreeNodeNoReplace(*this, ...)`. Then for `i = enteredCount` down to `1`, visit `spine[i - 1]->_right` (unless `*stopFlag_`) and always unwind `onLeave(spine[i - 1])` (if `hotMask_.test(BinaryExpression) && onLeave`).
     - **`AssignmentExpressionNode` with `=` right spine** (`_operator->str() == "="` and `_right` is an `AssignmentExpressionNode` with `=`):
       1. Collect spine outermost→innermost into `llvh::SmallVector<ESTree::AssignmentExpressionNode *, 32> spine`.
       2. Walk `i = 0..n-1`: if `*stopFlag_` break; if `hotMask_.test(AssignmentExpression)` and `!onEnter(spine[i])` break (pruning the rest of the spine); record `enteredCount = i + 1`; visit `spine[i]->_left` via `ESTree::visitESTreeNodeNoReplace(*this, ...)`.
       3. If `enteredCount == spine.size() && !*stopFlag_`, visit `spine.back()->_right` via `ESTree::visitESTreeNodeNoReplace(*this, ...)`.
       4. If `hotMask_.test(AssignmentExpression) && onLeave`, unwind `onLeave(spine[i - 1])` for `i = enteredCount` down to `1`.

2. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.h`**
   - Change `void prepassEnvScopes()` to `bool prepassEnvScopes()`.
   - Remove `bool subtreeHasFunctionDeclOrPromoted(ESTree::Node *node) const;`.
   - Add member `uint32_t assignRecursionDepth_{0};` (reset to `0` in `resetForAttempt`).
   - Declare `ExprVal genSHBuiltin(ESTree::CallExpressionNode *call, ESTree::IdentifierNode *builtin, uint32_t dstReg);`.
   - Declare `ExprVal genLongAssignmentChain(ESTree::AssignmentExpressionNode *ae, uint32_t dstReg);`.
   - Declare helper `void reportPrepassDepthError(ESTree::Node *n)` (reports `"Too many nested expressions/statements/declarations"` directly to `context_.getSourceErrorManager()`).
   - Factor `getClosureParentEnvMetadata(uint32_t &outEnvDepth, DirectScopeID &outScopeID, const DirectScopeTable *&outTable)` out of `getClosureParentEnv()` (matching `DirectFuncEmitter.cpp:3560-3583` without emitting any bytecode or allocating a temp: uses `curEnvDepth_`, `curDirectScopeID_`, and `curEnvReg_ != kInvalidReg ? &modCtx_.scopeTable : parentScopeTable_`), and declare `uint32_t reserveDirectRegularChild(ESTree::FunctionLikeNode *fn, ESTree::Node *parentNode, Identifier nameHint, EnvSlotRef homeObjectSlot, uint32_t incomingEnvDepth, DirectScopeID parentScopeID, const DirectScopeTable *parentTable, bool isLazyStub)` sharing `compiledChildIDs_` + non-arrow capture setup cleanly between `genFunctionExpr` and discarded object accessors without emitting `CreateClosure`.

3. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp`**
   - Copy `FUNC_HEADER_FIELDS` local `fLoopDepthWidth` extraction + `static_assert(fLoopDepthWidth < 32 && sema::kMaxFunctionLoopDepth == ((uint32_t{1} << fLoopDepthWidth) - 1), ...)` into `DirectFuncEmitter.cpp` (Task 2 removes the old copy from `BytecodeGenerator.cpp` and updates `SemContext.h:22-24`).
   - Change `prepassEnvScopes()` to return `bool`:
     - Thread `bool prepassFailed = false` stop flag and `onDepthExceeded = [&](ESTree::Node *n) { prepassFailed = true; reportPrepassDepthError(n); }` through **every** prerequisite walk: `collectSubtreeScopes`, `walkCurrentFuncExecutableAST` (`:1016,1256,1293,1415`), `walkWithLoopEnvs`, and `collectSubtreeHomeObjs`.
     - Bail out immediately (`if (prepassFailed) return false;`) before allocating any `ScopeEntry` in `modCtx_.scopeTable` or proceeding into later prepass phases.
   - In `DirectFuncEmitter::emit()` (`:498-503`): check `if (!prepassEnvScopes()) return nullptr;`.
   - In `DirectFuncEmitter::tryEvalConstExpr` (`:5257-5295`): handle left-nested `+`/`-` `BinaryExpression` chains iteratively (preserving the 1,024-byte string-concatenation limit at `:5270`, left-to-right subtraction semantics, and returning `false` immediately on the first non-const operand).
   - Delete `DirectFuncEmitter::subtreeHasFunctionDeclOrPromoted` (`:5393-5432`).
   - Keep existing conservative `onDepthExceeded` handlers in `treeDoesNotCapture` (`:112`) and `collectLocalMutations` (`DirectFuncEmitter-expr.cpp:244`).

4. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-gen.cpp`**
   - In `buildGeneratorLayout()` (`:271-445`):
     - Check `if (!prepassEnvScopes()) return false;` at `:278` (before the `materializeRoot_` assert!).
     - Thread `bool prepassFailed = false` + `onDepthExceeded` into `walkInnerAst`'s `walkDirectExecutableAST` (`:382-433`), and check `if (prepassFailed) return false;` before validating sizes / returning `true`.

5. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-expr.cpp`**
   - In `genExpr` `default:` (`:560`): replace `llvm_unreachable(...)` with `stageError(node->getSourceRange(), "Invalid expression encountered"); return ExprVal::makeUndefined();`.
   - In `genCallExpr` (`:2528`): detect non-computed `MemberExpression` whose `_object` is `ESTree::SHBuiltinNode` and dispatch to `genSHBuiltin(call, llvh::cast<ESTree::IdentifierNode>(mem->_property), dstReg)`.
   - Implement `DirectFuncEmitter::genSHBuiltin`:
     - `kw_.identCall`:
       - If `call->_arguments.size() < 2`: `stageError(..., "SH builtin 'call' requires at least 2 arguments"); return ExprVal::makeUndefined();`.
       - If any argument in `call->_arguments` is a `SpreadElementNode`: `stageError(..., "unsupported spread argument in $SHBuiltin.call"); return ExprVal::makeUndefined();`.
       - Collect all argument nodes (`argNodes[0]` = callee, `argNodes[1]` = thisArg, `argNodes[2..]` = call args) and compute `collectSuffixMutations(argNodes, suffixMutations)` (using suffix index `i + 1` for each operand `i`, matching `DirectFuncEmitter-expr.cpp:2725-2735`).
       - Evaluate `callee` (`argNodes[0]`) and `thisArg` (`argNodes[1]`) left-to-right, calling `copyToTemp` when `suffixMutations[1]` / `suffixMutations[2]` may mutate them; materialize to `calleeReg` / `thisReg`.
       - Evaluate remaining call arguments `argNodes[2..]` left-to-right with `suffixMutations[i + 1]` mutation snapshots into `callArgs`.
       - Allocate destination `dst` **strictly after** evaluating all operands (so an unwritten `dst` never spans a `yield`/`await` suspension point, matching `DirectFuncEmitter-expr.cpp:2773-2783`), emit `emitCallSequenceVals(dst, calleeReg, thisReg, callArgs)`, release owned `callArgs` in reverse order, then release `thisReg` and `calleeReg` if owned temps.
     - `kw_.identCNull`: return `ExprVal::makeNumber(0.0)`.
     - `kw_.identExternC`: `stageError(..., "extern_c cannot be used in legacy mode"); return ExprVal::makeUndefined();`.
     - `kw_.identModuleFactory`: return `genExpr(secondArg, dstReg)` (SemanticResolver validated 2 args, numeric literal, and FunctionExpression with `>= 2` params).
     - `kw_.identExport`: return `ExprVal::makeUndefined()`.
     - `kw_.identImport`: if `args.size() != 3`, `stageError(..., "$SHBuiltin.import with two arguments is only allowed inside $SHBuiltin.export"); return ExprVal::makeUndefined();`; else return `genExpr(thirdArg, dstReg)`.
     - `kw_.identFastArrayPop`: if `args.size() != 2`, `stageError(..., "fastArrayPop requires exactly two arguments")`, else `stageError(..., "fastArrayPop cannot be used in untyped mode")`; return `ExprVal::makeUndefined()`.
     - `kw_.identFastArrayLength` / `kw_.identObjectKeys` / `kw_.identObjectValues` / `kw_.identObjectEntries`: if `args.size() != 1`, `stageError(..., "<name> requires exactly one argument")`, else `stageError(..., "<name> cannot be used in untyped mode")`; return `ExprVal::makeUndefined()`.
     - Default: `stageError(..., "unknown SH builtin call"); return ExprVal::makeUndefined();`.
   - In `genAssignmentExpr` (`:2038-2100`):
     - Track cumulative recursive `genAssignmentExpr` depth with an RAII guard on `assignRecursionDepth_`.
     - When `opStr == "="` and `ae->_right` is an `=` `AssignmentExpressionNode`: probe right-spine length up to 65 links; if `assignRecursionDepth_ + probeLen <= 64`, keep the existing destination-driven recursive fast path (preserving the spec's 64-link fast path and zero extra `Mov` on `a = b = x + y` while bounding cumulative C++ recursion across nested `a = ... = (0, b = ... = (0, c = ... = 1))` groups!). Otherwise dispatch to `genLongAssignmentChain(ae, dstReg)`:
       - Collect right spine via `linearizeRight(ae, {"="})`.
       - Compute `LocalMutationSet chainMut` once over `ae` iff any link's `_left` is a `MemberExpressionNode` (if any `_left` is a `PatternNode`, mark `allMutated = true`).
       - Evaluate LHS left-to-right into `SmallVector<ChainTarget, 16>` (`PatternNode*` or `DirectLRef` created with `createLRef(e->_left, chainMut)`; `Ident` LRefs allocate 0 temps).
       - Extract `nameHint` from `chain.back()->_left` when it is an `IdentifierNode` (`ESTreeIRGen-expr.cpp:3174-3175`).
       - Evaluate `chain.back()->_right` with `dstReg = kNoReg` and `nameHint`; if mutable local, `copyToTemp`; materialize into `rhsReg` and keep it live across all stores.
       - Store right-to-left (`i = chain.size()` down to `1`): wrap each store in `ScopedLocChange slc(curLoc_, chain[i - 1]->getDebugLoc())` and emit `emitDestructuringStore` or `storeLRef` + `releaseLRef`.
       - Move into `dstReg` if requested and return.
   - In `genObjectExpr` (`:3216-3310, 3419-3435`):
     - Have `PropInfo::setValue`/`setGetter`/`setSetter` append any displaced eager (`!isLazyFunctionBody`) getter/setter (`{fn, prop, name}`) into a `llvh::SmallVector<DiscardedAccessor, 4> discardedAccessors` passed by reference.
     - **After** `homeObjectSlot` is resolved (`DirectFuncEmitter-expr.cpp:3419-3432`) and **only if `segmentMaps.size() > 1`** (Direct's exact equivalent of `hasComputedOrSpread`): obtain `(parentEnvDepth, parentScopeID, parentTable)` via `getClosureParentEnvMetadata(...)` (never hardcoding `&modCtx_.scopeTable` or depth 0!) and for each `da` in `discardedAccessors`, call `reserveDirectRegularChild(da.fn, da.prop, da.name, homeObjectSlot, parentEnvDepth, parentScopeID, parentTable, /* isLazyStub */ false)` — reusing `compiledChildIDs_` and non-arrow captured-state inheritance (`homeObjectSlot`, `clsConstructorSlot`, `clsInstElemInitSlot`) without emitting `CreateClosure` or allocating any temp register!

6. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter-stmt.cpp`**
   - In `genStatement` `default:` (`:84`): replace `llvm_unreachable(...)` with `stageError(stmt->getSourceRange(), "invalid statement encountered."); return;`.
   - In `genIfStatement` (`:256-274`): remove constant-condition branch skipping (`tryEvalConstExpr` + `subtreeHasFunctionDeclOrPromoted`), always emitting `genCondBranch` + both arms.
   - In `genWhileStatement` (`:327-335`): remove the dead constant-false `while (0)` skip (`!loop->isLabelIndexSet()`).

7. **`lib/BCGen/HBC/BCProviderFromSrc.cpp` & `lib/BCGen/HBC/HBC.cpp`**
   - Fix all 5 `transformASTForCompilation` null-pointer sites (`BCProviderFromSrc.cpp:224-230`, `HBC.cpp:165-177`, `HBC.cpp:272-283`, `HBC.cpp:487-495`, `HBC.cpp:716-728`) to capture raw `ESTree::Node *transformed = hermes::transformASTForCompilation(...)` and check `if (!transformed)` before casting/resolving.

8. **Tests added in Task 1:**
   - `test/BCGen/HBC/Direct/shbuiltin.js`: native `$SHBuiltin.call` (with mutations of callee, receiver, and earlier arguments, spread in every position, generator/async `yield`/`await` in args, `eval()`, `new Function()`, eager + lazy), `c_null`, `moduleFactory(0, function(global, require) { ... })`, `export`, `import`, plus exact diagnostics for `<2` args, spread, `extern_c`, 2-arg `import`, `fastArrayPop`/`fastArrayLength`/`objectKeys` arity & untyped rejection, and unknown builtin.
   - `test/BCGen/HBC/Direct/deep-chains.js`: 1,500-link AND **30,000-link** `+`/`-` chains (`x + 1 - 2 + ...`, mixed non-foldable operands, left-to-right subtraction, `(class {}) + 1 + ...`, >1,024-byte string concat), 1,500-link AND **30,000-link** `=` chains (`a = a = ... = 0`, genuinely nested short-group `a = ... = (0, b = ... = (0, c = ... = 1))` ASan stress, computed keys + setters + inner pattern overwriting RHS local + `yield` in key/RHS + distinct outer vs innermost `f = ... = g = function() {}` name inference), short `a = b = x + y` bytecode check, eager, `-lazy`, `eval()`, `new Function()`, and `-O0 -direct-eval=0` parity check, plus 30,001-link clean depth error.
   - Add dead-`if` TDZ (`function f() { if (false) { x; } let x = 1; }`), plain-vs-computed overwritten-accessor TDZ cases (including a discarded accessor capturing a grandparent's local through a non-materializing intermediate function), and a Task 1 check in `DirectInfraTest.cpp` verifying `fallbackReservations == 0` and `isDirectMode()` for `$SHBuiltin.call` and 1,500-link chains.

### Task 1 Verification
- Build & test `/tmp/sh-s1-asan` (`HermesBCGenTests`, `APITests`, `LIT_FILTER="BCGen/HBC/Direct"`) AND `/tmp/sh-s1-off` (`HermesBCGenTests`, `APITests`, `APILeanTests`).

---

## Task 2: Delete Direct-to-IR Fallback Bridge, Support Prepass, and All Cross-Pipeline IR Coupling + Migrate Existing Tests

**Goal:** Remove `isDirectBCFunctionSupported`, `buildDirectIRBridge`, `compilePendingFallbacks`, `DirectBridgeCache`, `generateDirectFallbackFunctionIR`, `generateFallbackFunctions`, `ISel` transaction staging, `preserveStringIDs`, `releaseFunctionIR`, `setModule`, `ScopeEntry::lexScopes`, `-Xdirect-force-fallback-generators`, and all fallback plumbing in `HBC.cpp`, `BCProviderFromSrc.cpp`, and `CompilerDriver.cpp`. Add `#ifndef NDEBUG` atomic IR-entry counter in `ESTreeIRGen::ESTreeIRGen()`. Migrate all existing unit and lit tests and add basic `unsupported-ast-errors.js` so every target compiles and passes.

### Files Modified / Deleted
1. **`include/hermes/IR/IR.h` & `lib/IR/IR.cpp`**
   - Remove all Direct-bridge `#ifdef HERMES_ENABLE_DIRECT_BCGEN` blocks (`DirectBridgeCache`, `directBridgeCache_`, `getOrCreateDirectDummyTopLevel`, `eraseFunctionFromAnyList`, `unpinAndDestroyScopeIfUnused`, `getOrCreateDirectBridgeCache`, `getDirectBridgeCache`, `lookupBridgedScope/Decl/Private`, `VariableScope::pinned_`/`isBridgedFromDirect_`/`bridgeScopeTable_`/`bridgeScopeID_`/`assignFixedSlotIndices`/`setPinned`/`setBridgedFromDirect`, `Module::assignFixedSlotIndices`, `#include "hermes/IR/IRBuilder.h"`).
   - Keep the `#else` half at `IR.cpp:1196-1200` (`if (!varScope->hasUsers())`).

2. **`include/hermes/IRGen/IRGen.h`, `lib/IRGen/IRGen.cpp`, `lib/IRGen/ESTreeIRGen.h`, `lib/IRGen/ESTreeIRGen.cpp`, `lib/IRGen/ESTreeIRGen-func.cpp`**
   - Remove all Direct-bridge `#ifdef HERMES_ENABLE_DIRECT_BCGEN` blocks (`DirectFallbackCapturedState`, `generateDirectFallbackFunctionIR`, `doDirectFallbackFunction`, `curBridgeParentVarScope_`, `bridgedPrivateTable_`, `bridgedPrivateLookup_`, `bridgedStoppedVarScope`, `outCreatedFuncs`, `DirectBridgeCache` lookups) and stale bridge doc comments (`IRGen.h:98-99,116-117`, `ESTreeIRGen.h:727-728,756-757,2123-2125,2184-2186`, `ESTreeIRGen-func.cpp:675-677`).
   - Keep the `#else` half at `ESTreeIRGen.cpp:237-251`.
   - Add `#ifndef NDEBUG` atomic test-only IR-entry counter: declare `resetIRGenEntryCountForTest()` and `getIRGenEntryCountForTest()` in `include/hermes/IRGen/IRGen.h`, define in `lib/IRGen/ESTreeIRGen.cpp`, and increment `sIRGenEntryCountForTest.fetch_add(1, std::memory_order_relaxed)` inside `ESTreeIRGen::ESTreeIRGen()` (`:122-134`).

3. **`lib/BCGen/HBC/ISel.{h,cpp}`, `lib/BCGen/HBC/BytecodeGenerator.{h,cpp}`, `include/hermes/Utils/Options.h`, `include/hermes/BCGen/HBC/Bytecode.h`, `include/hermes/BCGen/HBC/BCProviderFromSrc.h`, `include/hermes/Sema/SemContext.h`**
   - Remove all `#ifdef HERMES_ENABLE_DIRECT_BCGEN` blocks from `ISel.{h,cpp}` and `BytecodeGenerator.{h,cpp}` (keeping `#else` halves at `ISel.cpp:759-768` and `BytecodeGenerator.cpp:174-178,475-479`, and keeping `FUNC_HEADER_FIELDS` at `BytecodeGenerator.cpp:139-142` for `:155`).
   - Update `SemContext.h:22-24` comment to cite `DirectFuncEmitter.cpp` instead of `BytecodeGenerator.cpp`.
   - Remove `BytecodeGenerationOptions::preserveStringIDs` (`Options.h:98`), `BytecodeFunction::releaseFunctionIR()` (`Bytecode.h:173`), and `BCProviderFromSrc::setModule()` (`BCProviderFromSrc.h:222`).
   - Update `BytecodeModule::isDirectMode_` comment (`Bytecode.h:351`).
   - **Keep** `lib/CMakeLists.txt:66-68` (`hermesFrontend_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN`) for `SemContext.h` ODR safety.

4. **`include/hermes/BCGen/HBC/DirectBCGen.h`, `include/hermes/BCGen/HBC/DirectMeta.h`, `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`, `DirectFuncEmitter.{h,cpp}`, `DirectFuncEmitter-{class,expr}.cpp`**
   - Remove `#include "hermes/IR/IR.h"`, `"hermes/IR/IRBuilder.h"`, `"hermes/IRGen/IRGen.h"`, and `"../BytecodeGenerator.h"` from `DirectBCGen.h` and `DirectBCGen.cpp`. In `DirectBCGen.h:40-182`, delete the declarations of `isDirectBCFunctionSupported`, `buildDirectIRBridge`, `DirectGeneratorMode`, `setDirectGeneratorModeForTest`, `getDirectGeneratorModeForTest`, `recordDirectFallbackReservation`, `setFailOnFallbackRootIndexForTest`, `getFailOnFallbackRootIndexForTest`, and `DirectBatchStats::fallbackReservations`, and remove the `Module *fallbackMod` / `std::shared_ptr<Module> *` fallback parameters from `commitDirectBatchTransaction`, `rollbackDirectBatchTransaction`, `generateBytecodeModuleDirect`, `generateBytecodeFunctionLazyDirect`, and `generateBytecodeModuleForEvalDirect`.
   - Remove forward decls `Module`, `Function`, `VariableScope`, `ScopeEntry::lexScopes`, `OwnedBridgeScope`, `fallbackModule`, `ownedBridgeScopes`, custom `~DirectScopeTable()`, `StagedFunction::retainedIR`, `DirectPendingFallback`, `pendingFallbacks`, `reservedFallbackFuncIDs`, `batchFallbackIRFuncs` from `DirectMeta.h`.
   - In `DirectBCGen.cpp`: remove `staged.retainedIR = nullptr` in `drainDirectWorklist` (`:286`), remove `if (sf.retainedIR)` and `if (root.retainedIR)` blocks in `commitDirectBatchTransaction` (`:713-715,722-724`), and delete `bridgedDeclObeysTDZ`, `resolveBridgedSlotRef`, `getOrCreateFallbackModule`, `compilePendingFallbacks`, `unwindOwnedBridgeScopes`, `isDerivedConstructorScopeEntry`, `buildDirectIRBridge`, `isDirectBCFunctionSupported`, `DirectScopeTable::~DirectScopeTable()`, `DirectGeneratorMode`, `setDirectGeneratorModeForTest`, `getDirectGeneratorModeForTest`, `setFailOnFallbackRootIndexForTest`, `getFailOnFallbackRootIndexForTest`, `recordDirectFallbackReservation`, `DirectBatchStats::fallbackReservations`.
   - Simplify `commitDirectBatchTransaction`, `rollbackDirectBatchTransaction`, `executeDirectBatch`, `generateBytecodeModuleDirect`, `generateBytecodeFunctionLazyDirect` (preserving `rollbackScopeTableEntries`), and `generateBytecodeModuleForEvalDirect` (emitting `"Unable to find scope data for function in eval"` to `SourceErrorManager` when `stoppedEntry == nullptr`).
   - In `DirectFuncEmitter.{h,cpp}` & `-class.cpp` & `-expr.cpp`: remove `!isDirectBCFunctionSupported` from `objectNeedsHomeObject` (`:187`), remove fallback reservation branches (`:3955` and `-class.cpp:264`), remove `entry.lexScopes.push_back(...)` (`:1663,1777,1857,2016`), and clean up stale bridge/fallback comments (`DirectFuncEmitter.cpp:1422,1587-1589,1649`, `DirectFuncEmitter.h:1129`, `DirectFuncEmitter-expr.cpp:3418`, `Bytecode.h:361-362`, `IR.h:2436-2438`).

5. **`lib/BCGen/HBC/BCProviderFromSrc.cpp`, `lib/BCGen/HBC/HBC.cpp`, `lib/CompilerDriver/CompilerDriver.cpp`, `API/napi/hermes_napi{,_compile}.h`**
   - `BCProviderFromSrc.cpp:250-286`: `const bool tryDirect = compileFlags.directBCGen && !runOptimizationPasses;`; call `generateBytecodeModuleDirect` without `fallbackMod`; pass `nullptr` for `M`; on `!BM` or errors, return `{nullptr, errorCount > 0 ? getErrorString() : "Direct bytecode generation failed"}` (never falling through to IR!).
   - `CompilerDriver.cpp`: remove `ForceDirectFallbackGenerators` (`:158`, `:2150-2153`); gate non-JS parser flags (`#if HERMES_PARSE_FLOW` `context->getParseFlow()`, `#if HERMES_PARSE_JSX` `context->getParseJSX()`, `#if HERMES_PARSE_TS` `context->getParseTS() && !context->getTransformTS()`) at `:2156`; remove `fallbackMod`; on `!bm` or errors, return `ParsingFailed` (never falling through to IR!).
   - `HBC.cpp`:
     - Direct lazy path (`:193-222`): remove `fallbackMod` / `setModule`; check `outputManager.haveErrors()` before calling `outputManager.getErrorString()`.
     - IR lazy path (`:225-355`): add `#ifdef HERMES_ENABLE_DIRECT_BCGEN` `assert(!bcModule->isDirectMode() && ...);` `#endif` BEFORE `lazyFunc.getFunctionIR()`; delete mixed Direct+IR block (`:294-350`).
     - Direct eval path (`:505-634`): delete standalone eval-root IR fallback block (`:509-595`) and `evalFallbackMod`; check `outputManager.haveErrors()` before calling `outputManager.getErrorString()`.
     - `getVariableInfoAtDepth` (`:1179-1296`): keep Direct lookup (`:1186-1217`), delete bridged-scope walk (`:1219-1273`), and share the standard IR `VariableScope` walk.
     - Drop `#include "hermes/IR/IRBuilder.h"` if unused.
   - Update stale comments in `API/napi/hermes_napi.h:198` and `API/napi/hermes_napi_compile.h:31`.

6. **Existing test migrations (preserving all non-bridge coverage) + basic `unsupported-ast-errors.js`:**
   - Rename `test/BCGen/HBC/Direct/force-fallback-generators-flag.js` → `test/BCGen/HBC/Direct/generator-nonsimple-arguments.js`, strip fallback RUN lines/prefixes/comments, keep native eager, lazy, and `-dump-bytecode` (`ReifyArgumentsStrict` + `arguments.callee` `TypeError`) checks.
   - Remove `-Xdirect-force-fallback-generators` RUN lines from `ir-fallback-bridge.js`, `classes-lazy-and-fallback.js`, and `lazy-direct.js`.
   - Add initial `test/BCGen/HBC/Direct/unsupported-ast-errors.js` (`import("x")`, `with`, `import.meta`, `using`).
   - Update `unittests/BCGen/DirectInfraTest.cpp` (explicitly `#include "hermes/IRGen/IRGen.h"` for `#ifndef NDEBUG` IR-entry counter):
     - Delete the 7 bridge-only fixtures (`VariableScopeAssignFixedSlotIndices`, `AssignFixedSlotIndicesPreservesVariableScopesInvariant`, `ModuleUnpinAndDestroyScopeIfUnused`, `ModuleEraseFunctionFromAnyListAndBridgeCache`, `SemContextDirectScopeTableTeardownErasesBridgeCache`, `GetVariableInfoAtDepthIRBridgedToDirectScopeTable`, `DirectBridgeCachePrivateEntriesAndDerivedThis`).
     - Trim `BytecodeModuleLiteralBufferAppendHelpers`, `DirectScopeTablePrivateDeclsRollback`, `LazyAsyncGeneratorHeaderKind`, `NativeGeneratorHeadersRetriesAndSlotBounds` (keeping eager non-debug 65,536-slot tests unchanged!), `NativeGeneratorBatchRollbackAndFuncIDReuse`, `NativeGeneratorZeroFallbackCompileProof` (keeping `{false, true}` eager/lazy loop, adding `debug = true` retained-data check + `#ifndef NDEBUG` `getIRGenEntryCountForTest() == 0` with positive IR control!), and migrate Task 1's `$SHBuiltin.call` / 1,500-link chain `fallbackReservations == 0` check to `#ifndef NDEBUG` `getIRGenEntryCountForTest() == 0` + `bm->isDirectMode() && provider->getModule() == nullptr`.
     - Convert `FallbackBatchRollbackAndFuncIDReuse` → `DirectBatchRollbackReusedFuncIDSourceAndDebugInfo`: use 550-byte function threshold + 500-byte padded lazy parents `P`/`P2` so eager `C1` emits literals + debug + 10-case `StringSwitchImm` before `C2` hits TDZ; verify `C3` reuses the funcID with exact source text, decoded line **and column**, `StringSwitchImm` allocation (`strSwitchBefore + 1`), and cached error identity (matching `DirectInfraTest.cpp:1260-1272`).
   - Update `unittests/API/DebuggerTest.cpp` (explicitly `#include "hermes/IRGen/IRGen.h"`):
     - Delete `StandaloneEvalRootIRFallbackWithLazyMethod` after porting BOTH `done === false` and non-generator `lazyMethod()` checks (`:2221-2227,2301-2307`) into `StandaloneEvalRootNativeWithLazyMethod`.
     - Convert `SmartCompilationFallbackRollbackAndReuse` → `SmartCompilationNativeRollbackAndReuse`: because `makeHermesRuntime` keeps the default 160-byte function threshold, keep eager `C1`, `C2`, and `C3` strictly under 160 bytes inside >160-byte lazy parents `P`/`P2` (`C1` allocates an object literal `{a: 1, b: 2}` + source + debug before `C2` fails with TDZ; `StringSwitchImm` rollback remains verified in `DirectInfraTest` with 550-byte threshold); verify `toString()` and breakpoint resolution & hit on reused funcID `C3`.
     - Rename `EvalRootIRFallbackArrowArguments` (`:2453`) → `EvalRootNativeArrowArguments` and update stale bridged-capture comments.
     - Convert `IRFallbackAsyncGeneratorInspectionAndEvalUnderDirectAncestors` → `NativeAsyncGeneratorInspectionAndEvalUnderDirectAncestors`, `DirectRootEvalWithNestedIRFallbackStandaloneTeardown` → `DirectRootEvalWithNestedGeneratorStandaloneTeardown`, `DirectClassBaseAndDerivedConstructorEvalInFrame`, `DirectClassPrivateEvalDirectAndIRFallback` → `DirectClassPrivateEvalInFrame`, `NativeGeneratorAndAsyncTask2Execution`, `NativeGeneratorCleanupTask3Execution`, `NativeYieldStarAwaitForAwaitTask4Execution`, `ZeroFallbackEagerAndLazyExecutionProof` (replacing removed failure hook with `#ifndef NDEBUG` `resetIRGenEntryCountForTest()` / `EXPECT_EQ(getIRGenEntryCountForTest(), 0u)` after execution and microtask draining!), `StandaloneEvalRootNativeWithLazyMethod`, and Parts 3 & 4 of `GeneratorDetailedStepColumnBraceArrowAndAsyncBreak` (native Direct lazy rollback preserving live `{alpha: 10, beta: 20}` literals and throwing `SyntaxError`).

### Task 2 Verification
- Build & test BOTH `/tmp/sh-s1-asan` (`HermesBCGenTests`, `APITests`, `LIT_FILTER="BCGen/HBC/Direct|jit/direct-generators"`) AND `/tmp/sh-s1-off` (`HermesBCGenTests`, `APITests`, `APILeanTests`).

---

## Task 3: Expand Negative, Rollback, Wide-Retry, and Runtime Zero-IR-Entry Tests (Split Properly Across `DirectInfraTest` and `DebuggerTest`)

**Goal:** Add full end-to-end lit and C++ test coverage split strictly according to target linkage (`DirectInfraTest.cpp` for compile-only `BCProviderFromSrc`/`compileLazyFunction`/`compileEvalModule` checks; `DebuggerTest.cpp` for VM execution, runtime `eval()`, `new Function()`, debugger `evalInFrame()`, and sibling class execution!).

### Files Modified
1. **`test/BCGen/HBC/Direct/unsupported-ast-errors.js`**
   - Expand with `if (false) { import("x"); }`, `if (false) { (() => import("x"))(); }`, `if (false) { class C { static { import("x"); } } }`, `({ get a() { return import("x"); }, a: 0, ["b"]: 1 })` (eager error vs forced `-lazy` deferred pass), `({ get a() { return import("x"); }, a: 0, ...{} })`, duplicate getter/setter wide-retry check, plain-object `({ get a() { return import("x"); }, a: 0 })` & `({ get a() { y; let y = 1; }, a: 0 })` (must compile cleanly!), `function f() { if (false) { x; } let x = 1; } f();` (`-Xenable-tdz -Xes6-block-scoping`, eager + lazy), `++f()`, `export default 1`, `import x from "y"`, `eval('import("x")')`, `new Function('import("x")')`, lazy function containing `import("x")` throwing `SyntaxError` on first call, `-Od -transform-ts -lazy` on `function f() { enum E { A } } f();`, and `({ [key]: log.push("value") })` ECMAScript key-before-value ordering check.
2. **`unittests/BCGen/DirectInfraTest.cpp`** — add `TEST(DirectInfraTest, DirectModeZeroIRCompileAndRollback)`:
   - `#ifndef NDEBUG` positive IR control: `BCProviderFromSrc::create` with `directBCGen = false` increments `getIRGenEntryCountForTest() > 0`, followed by `resetIRGenEntryCountForTest()`.
   - Retained `debug = true, lazy = true` (explicit small thresholds `100`/`150`, verifying lazy stubs exist before `compileLazyFunction`) verifying `bm->isDirectMode() == true`, `provider->getModule() == nullptr`, and `irGenEntries == 0` before and after `compileLazyFunction` across regular functions, classes, generators, async functions, `for await`, and `$SHBuiltin.call`.
   - Compile-only negative cases resetting and asserting `irGenEntries == 0`:
     - Eager `BCProviderFromSrc::create` returning `provider == nullptr`: `import("x")`, `if (false) { import("x"); }`, `({ get a() { return import("x"); }, a: 0, ["b"]: 1 })`, `with ({}) {}`, `import.meta`, `using x = {}`, and `requireSingleFunction = true` with `"(function() { return import('x'); })"`.
     - Existing-provider lazy / eval failures: `compileLazyFunction` on non-erasable TS (`enableTS = true`) returning `{false, err}` with matching cached error on second call, and `compileEvalModule` with invalid `directScopeID == 0` returning `data->success == false` without asserting in `SimpleDiagHandler`.
   - Separate wide-mode `import("x")` cases (each with its own `resetDirectBatchStatsForTest()`, `resetIRGenEntryCountForTest()`, and custom `DiagHandlerTy` capturing all diagnostics):
     - Generator outer default parameter with `import("x")` before 260 `one()` args: assert `outerWideRetries == 1 && allErrors.size() == 1 && irGenEntries == 0`.
     - Ordinary function with `import("x")` before 260 `one()` args: assert `allErrors.size() == 1 && irGenEntries == 0` (plus a companion valid 260-`one()` ordinary function asserting `frameSize > 256` to prove the exact same shape triggers wide-mode retry!).
   - Failed lazy class compilation rolling back `DirectScopeTable` (`scopes`, `declSlots`, `privateDecls`, `primaryScopeID`) and `BytecodeModule` (`numFunctions`, literals, shapes, `StringSwitchImm`) cleanly so a subsequent sibling class compiles cleanly (`irGenEntries == 0`).
3. **`unittests/API/DebuggerTest.cpp`** — add `TEST(DirectDebuggerTest, ZeroIREntryRuntimeEvalAndLazyClassRollback)`:
   - `#ifndef NDEBUG` positive IR control (runtime with `withDirectBCGen(false).withDirectEval(false)` increments `getIRGenEntryCountForTest() > 0`), then resets counter.
   - Runtime execution with `withDirectBCGen(true).withDirectEval(true)` exercising positive + negative `eval()`, `new Function()`, and debugger `evalInFrame()` (including `import("x")`), draining microtasks, and asserting `getIRGenEntryCountForTest() == 0`.
   - Separate debugger TS-eval test building a retained parent provider via `BCProviderFromSrc::create` with `compileFlags.directBCGen = true`, `compileFlags.debug = true`, `compileFlags.enableTS = true` and running via `runBytecode`, then calling debugger `evalInFrame` with non-erasable TS (`enum E { A }`) and asserting clean error + `irGenEntries == 0`.
   - Failed lazy class compilation followed by successful sibling class compilation **and execution** verifying live literals and zero IR entry (`getIRGenEntryCountForTest() == 0`).

### Task 3 Verification
- Build & test BOTH `/tmp/sh-s1-asan` (`HermesBCGenTests`, `APITests`, `LIT_FILTER="BCGen/HBC/Direct|jit/direct-generators"`) AND `/tmp/sh-s1-off` (`HermesBCGenTests`, `APITests`, `APILeanTests`).

---

## Task 4: Full Verification Matrix, Structural Checks, and Release Size/Callgrind Measurement

1. **Directional dependency checks:**
   - Zero `#include "hermes/IR/`, `#include "hermes/IRGen/`, or `#include "../BytecodeGenerator.h"` in `include/hermes/BCGen/HBC/Direct*.h` and `lib/BCGen/HBC/DirectBCGen/*`.
   - Zero `#ifdef HERMES_ENABLE_DIRECT_BCGEN` in `include/hermes/IR/`, `lib/IR/`, `include/hermes/IRGen/`, `lib/IRGen/`, `lib/BCGen/HBC/ISel.*`, `lib/BCGen/HBC/BytecodeGenerator.*`, `include/hermes/Utils/Options.h`.
2. **All local CMake suites:**
   - ASan + Debug + Debugger + JIT (`/tmp/sh-s1-asan`): `HermesBCGenTests`, `APITests`, Direct + JIT lit, `od-flag.js`, x86_64 `-Xjit=force` on `generators.js`, `async-functions.js`, `shbuiltin.js`, `deep-chains.js`.
   - `HERMES_ENABLE_DIRECT_BCGEN=OFF` (`/tmp/sh-s1-off`): `HermesBCGenTests`, `APITests`, `APILeanTests`, and full `ninja check-hermes` (`-j16` lit).
3. **All 4 Buck2 suites:**
   - `buck2 test fbsource//xplat/static_h:HermesUnitTests`
   - `buck2 run fbsource//xplat/static_h:lit`
   - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:lit` (interpreter + `-Xjit=force`)
   - `buck2 test fbsource//xplat/static_h:testsuite_tests_direct fbsource//xplat/static_h:testsuite_tests_direct_lazy`
4. **Release `.text`, stripped binary size, and Callgrind `Ir` comparison** vs pinned `557c0d5c50ca` binaries (`/tmp/s1_base_{on,off}_hermes`, `/tmp/s1_base_on_hermesc`).
