# Design: Zero-Fallback DirectBCGen (Removing the Direct-to-IR Fallback Bridge)

**Date:** 2026-12-24
**Base commit:** `fb93facada98` (`D140936503`, native DirectBCGen generators and async functions)
**Goal:** Eliminate every Direct-to-IR fallback path, support prepass, and cross-pipeline scope bridge from DirectBCGen so that all untyped runtime JavaScript (`-Od`, `eval()`, `new Function()`, lazy compilation, and `-Xg3` debugger `evalInFrame`) compiles 100% natively in DirectBCGen, and remove all DirectBCGen fallback-bridge code from `lib/IR/`, `lib/IRGen/`, `lib/BCGen/HBC/ISel.*`, and `lib/BCGen/HBC/BytecodeGenerator.*`.

This is **Step 1** toward allowing runtime `hermesvm` builds to compile and execute JavaScript from source without linking the IR/optimizer/SH compiler pipeline. Step 1 eliminates all fallback execution, all Direct-to-IR bridge ownership, and all direct `#include "hermes/IR/..."`, `#include "hermes/IRGen/..."`, and `#include "../BytecodeGenerator.h"` dependencies from `DirectBCGen`. Step 2 will decouple the remaining transitive `Bytecode.cpp`/`BCProviderFromSrc.h`/`HBC.h` → `IR.h` compile/link dependencies and gate the IR libraries out of runtime `hermesvm` builds.

---

## 1. Motivation and Current State

With native generator and async emission in `D140936503`, DirectBCGen still carries ~1,500 lines of cross-pipeline IR fallback machinery introduced before classes, generators, and async functions existed:

1. **Per-function support prepass (`isDirectBCFunctionSupported`, `lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp:1116-1261`):** walks every top-level `ProgramNode`, nested function (`DirectFuncEmitter.cpp:3955`), class constructor (`DirectFuncEmitter-class.cpp:264`), object-literal method (`DirectFuncEmitter.cpp:187`), lazy function (`DirectBCGen.cpp:1339`), and debugger `eval` (`HBC.cpp:509`).
2. **Direct-to-IR scope bridge:** `buildDirectIRBridge` (`DirectBCGen.cpp:794-976`), `DirectBridgeCache` (`include/hermes/IR/IR.h:2238`), `VariableScope` bridge fields & methods (`IR.h:1438-1543`), `Module::getOrCreateDirectDummyTopLevel`/`eraseFunctionFromAnyList`/`unpinAndDestroyScopeIfUnused`/`assignFixedSlotIndices` (`IR.h:2525-2633`, `IR.cpp:765-1200`), `DirectScopeTable::fallbackModule`/`ownedBridgeScopes`/`lexScopes` (`DirectMeta.h:109-158`), and bridged variable lookup in `HBC.cpp:1219-1273`.
3. **IR fallback emission:** `DirectFallbackCapturedState` & `generateDirectFallbackFunctionIR` (`include/hermes/IRGen/IRGen.h:66-128`, `lib/IRGen/IRGen.cpp:55-115`), `ESTreeIRGen::doDirectFallbackFunction` / `curBridgeParentVarScope_` / `bridgedPrivateTable_` / `bridgedPrivateLookup_` / `bridgedStoppedVarScope` (`lib/IRGen/ESTreeIRGen.h:677-780,2127-2240`, `ESTreeIRGen.cpp:231-520`, `ESTreeIRGen-func.cpp:1075`), `BytecodeModuleGenerator::generateFallbackFunctions` (`BytecodeGenerator.h:143-163`, `BytecodeGenerator.cpp:1003-1195`), `HBCISel` `DirectBatchTransaction *tx` debug staging (`ISel.h:24-41`, `ISel.cpp:291-764`), `BytecodeGenerationOptions::preserveStringIDs` (`Options.h:98`), `BytecodeFunction::releaseFunctionIR()` (`Bytecode.h:173`), and `BCProviderFromSrc::setModule()` (`BCProviderFromSrc.h:222`).
4. **Mixed-module `HBC.cpp` plumbing:** `fallbackMod` threading (`HBC.cpp:195-220`), mixed Direct+IR lazy fallback (`HBC.cpp:294-350`), and standalone eval-root IR fallback (`HBC.cpp:509-595`).
5. **Test-only fallback hooks:** `-Xdirect-force-fallback-generators` (`CompilerDriver.cpp:158`), `DirectGeneratorMode::ForceFallback`, `setFailOnFallbackRootIndexForTest`, and `DirectBatchStats::fallbackReservations` (`DirectBCGen.h:139-182`).

### Pinned Pre-Step-1 Release Baseline (`557c0d5c50ca`, x86_64 Linux Release `-O3`)
- `hermes` `.text` (`HERMES_ENABLE_DIRECT_BCGEN=ON`): `4,678,262 B` (stripped binary `6,218,336 B`)
- `hermes` `.text` (`HERMES_ENABLE_DIRECT_BCGEN=OFF`): `4,305,654 B` (stripped binary `5,804,640 B`)
- Callgrind `Ir`:
  - Mixed 300-function compile-only (`hermesc -Od`): `36,160,834`
  - Non-generator compile+exec (`hermes -Od`, ON): `16,269,459`
  - Non-generator compile+exec (`hermes -O`, OFF): `71,197,849`

---

## 2. Exhaustive Audit of Every AST Node Reaching Codegen (Parser + Transforms + Sema)

Every AST node kind constructed by `lib/Parser/JSParserImpl.cpp`, `lib/AST/TransformAST.cpp`, and **synthesized by `lib/Sema/SemanticResolver.cpp`** for untyped JavaScript was audited against `SemanticResolver.cpp`, `ESTreeIRGen-{expr,stmt}.cpp`, and `DirectBCGen/`:

| Construct / AST Node | `SemanticResolver` (`compile_ == true`, `!typed_`, `!useCJSModules`) | IRGen behavior | DirectBCGen behavior after Step 1 |
| --- | --- | --- | --- |
| `SHBuiltinNode` (synthesized by `SemanticResolver.cpp:1208-1252` on undeclared `$SHBuiltin.<prop>(...)` even in untyped mode) | Rewrites `$SHBuiltin` to `SHBuiltinNode`; validates `moduleFactory`, `export`, `import` | Lowers `call`, `c_null`, `extern_c` (error), `moduleFactory`, `export`, `import`; also emits unchecked `FastArray` ops (`fastArrayPop`/`fastArrayLength`) and casts Flow types (`objectKeys`/`objectValues`/`objectEntries`) (`ESTreeIRGen-expr.cpp:761-1027`) | **Implemented natively** via `DirectFuncEmitter::genSHBuiltin` (§3.1) for all untyped-safe builtins (`call`, `c_null`, `moduleFactory`, `export`, `import`) with exact diagnostics; typed-only `FastArray`/Flow/FFI intrinsics safely rejected via `stageError` after arity checks |
| Long `+`/`-` binary chains and `=` assignment chains (up to 30,000 links) | Linearized iteratively (`SemanticResolver.cpp:428-478`, `ESTree.h:1407-1412`, `test/Sema/deep-ast-err.js`) | Linearized iteratively (`ESTreeIRGen-expr.cpp:2965-2967,3159-3161`) | **Linearized iteratively** in `DirectTreeWalker`, `tryEvalConstExpr`, and `genAssignmentExpr` (§3.2) |
| `WithStatementNode` | Rejected (`SemanticResolver.cpp:794`: `"with statement is not supported"`) | Unreachable | Unreachable (`genStatement` default still reports staged error defensively) |
| `VariableDeclarationNode` (`using` / `await using`) | Rejected (`SemanticResolver.cpp:350`: `"using declarations are not yet supported"`) | Unreachable | Unreachable |
| `UpdateExpressionNode` (non-LValue) | Rejected (`SemanticResolver.cpp:491`; `isLValue` at `:2847` accepts only `IdentifierNode` and `MemberExpressionNode`) | Unreachable | Unreachable |
| `MetaPropertyNode` (non-`new.target`) | Rejected (`SemanticResolver.cpp:895-906`: `"'import.meta' is currently unsupported"` / `"invalid meta property"`) | `llvm_unreachable` (`ESTreeIRGen-expr.cpp:3431`) | Unreachable (`genMetaProperty` at `DirectFuncEmitter-expr.cpp:875-890` keeps `new.target` assertion) |
| `ImportDeclaration`, `Export*Declaration` | Rejected when `!useCJSModules` (`SemanticResolver.cpp:911,1601,1610,1640`) | Lowered only under `-commonjs` | `-commonjs` stays on IR via `shouldUseDirectBCGen()` (`CompilerDriver.cpp:2485`) |
| `DecoratorNode` (class, method, property, private property) | Rejected (`SemanticResolver.cpp:949,1002,1050,1153`: `"decorators are not supported"`) | Unreachable | Unreachable |
| `CoverEmptyArgs`, `CoverTrailingComma`, `CoverInitializer`, `CoverRestElement` | Rejected (`SemanticResolver.cpp:1645-1660`) | Unreachable | Unreachable |
| `ImportExpressionNode` (`import(...)`) | Passes `SemanticResolver` (used by `DependencyExtractor`, `AST2JS`, `FlowChecker`) | Compile error (`ESTreeIRGen-expr.cpp:273-275`: `"Invalid expression encountered"`) | **Staged compile error** via `stageError` in `DirectFuncEmitter::genExpr` default (`"Invalid expression encountered"`) (§3.3) |
| Untyped `-parse-flow` / `-parse-jsx` / unstripped `-parse-ts` CLI flags | Allowed by CLI flags (`CompilerDriver.cpp:530-576,1313-1343`); never enabled in `BCProviderFromSrc::create` except `enableTS`, which sets `ParseTS = true` and `TransformTS = true` (`BCProviderFromSrc.cpp:144-147`) and strips TS in `TransformAST.cpp:19-24` | Handled under `#if HERMES_PARSE_FLOW` or error | Routed to unoptimized IR at `CompilerDriver.cpp:2156` (§3.5); null-pointer bug on failed `stripTS` fixed at all 5 `transformASTForCompilation` sites (§3.4) |
| Dead constant `if (false)` / `if (true)` branches & overwritten eager object accessors | Both arms / accessors resolved | IRGen visits both arms (`ESTreeIRGen-stmt.cpp:268-289`), emits overwritten accessors only when `hasComputedOrSpread` is true (`ESTreeIRGen-expr.cpp:2479-2509`), and skips them on plain objects | Constant-`if` skip removed (and dead `while (0)` skip removed); overwritten eager accessors validated iff `segmentMaps.size() > 1` (§3.3) |

**Known intentional Direct vs. IR divergences:**
- *(Pre-existing)* DirectBCGen evaluates computed object-literal property keys via early `ToPropertyKey` before property value evaluation (`DirectFuncEmitter-expr.cpp:3515-3534`), matching ECMAScript; IRGen defers `ToPropertyKey` on ordinary non-inferred data properties (`ESTreeIRGen-expr.cpp:2387-2410`).
- *(Pre-existing)* DirectBCGen reifies strict unmapped `arguments` in sloppy generators with non-simple parameters (`DirectFuncEmitter-gen.cpp:636-645`), matching ECMAScript; IRGen selects loose `arguments` (`ESTreeIRGen-func.cpp:838-842`).
- *(New intentional behavior change in Step 1)* Typed-only `FastArray` and Flow-typed `$SHBuiltin` intrinsics (`fastArrayPop`, `fastArrayLength`, `objectKeys`, `objectValues`, `objectEntries`) are rejected at compile time in untyped DirectBCGen (§3.1) rather than emitting unchecked `vmcast<FastArray>` (`Interpreter.cpp:2760`, `HermesBuiltin.cpp:1084`) or asserting on `flow::ClassType`. IR-compiled code still accepts `fastArrayLength`/`fastArrayPop` (including `eval("$SHBuiltin.fastArrayLength(a)")` from `-typed`).

---

## 3. Detailed Design

### 3.1 Native Untyped `$SHBuiltin.*` Support (`DirectFuncEmitter-expr.cpp`)
In `DirectFuncEmitter::genCallExpr` (`DirectFuncEmitter-expr.cpp:2528`), check before member-call lowering:
```cpp
if (auto *mem = llvh::dyn_cast<ESTree::MemberExpressionNode>(call->_callee);
    mem && !mem->_computed && llvh::isa<ESTree::SHBuiltinNode>(mem->_object)) {
  return genSHBuiltin(
      call, llvh::cast<ESTree::IdentifierNode>(mem->_property), dstReg);
}
```
`DirectFuncEmitter::genSHBuiltin(call, builtin, dstReg)` handles every `$SHBuiltin` form reachable in untyped code (matching `ESTreeIRGen-expr.cpp:761-1027` and using `stageError` so wide-mode retries never duplicate diagnostics):

1. **`$SHBuiltin.call(callee, thisVal, ...args)`** (`kw_.identCall`):
   - If `call->_arguments.size() < 2`: `stageError(call->getSourceRange(), "SH builtin 'call' requires at least 2 arguments")`, return `ExprVal::makeUndefined()`.
   - If ANY argument in `call->_arguments` is a `SpreadElementNode` (untyped code has no Flow `TupleType`): `stageError(call->getSourceRange(), "unsupported spread argument in $SHBuiltin.call")`, return `ExprVal::makeUndefined()`.
   - Compute suffix mutation sets across `[callee, thisVal, args...]` (matching `genCallExpr` at `DirectFuncEmitter-expr.cpp:2725-2735,2774-2783`) and copy any mutable local `callee`, `thisVal`, or argument to a temp via `copyToTemp` when a later argument may mutate it (e.g., `$SHBuiltin.call(f, null, (f = g, 1))` calls the original `f`). Preserve temporary liveness across any nested `yield`/`await` in generator/async functions, and emit `emitCallSequenceVals(dst, calleeReg, thisReg, argVals)`.
2. **`$SHBuiltin.c_null()`** (`kw_.identCNull`):
   - Return `ExprVal::makeNumber(0.0)`.
3. **`$SHBuiltin.extern_c(...)`** (`kw_.identExternC`):
   - `stageError(call->getSourceRange(), "extern_c cannot be used in legacy mode")`, return `ExprVal::makeUndefined()`.
4. **`$SHBuiltin.moduleFactory(modId, factoryFn)`** (`kw_.identModuleFactory`):
   - `SemanticResolver::visitModuleFactory` already validated 2 arguments, unsigned numeric literal `modId`, and `FunctionExpressionNode` `factoryFn`. Return `genExpr(factoryFn, dstReg)`.
5. **`$SHBuiltin.export(...)`** (`kw_.identExport`):
   - Metadata-only (processed by `SemanticResolver::visitModuleExport`). Return `ExprVal::makeUndefined()`.
6. **`$SHBuiltin.import(modId, name, fallbackExpr)`** (`kw_.identImport`):
   - If `call->_arguments.size() != 3`: `stageError(call->getSourceRange(), "$SHBuiltin.import with two arguments is only allowed inside $SHBuiltin.export")`, return `ExprVal::makeUndefined()`.
   - Return `genExpr(thirdArg, dstReg)`.
7. **Typed-only `FastArray` and Flow-typed intrinsics (`fastArrayPop`, `fastArrayLength`, `objectKeys`, `objectValues`, `objectEntries`):**
   - Preserve IRGen's explicit arity diagnostics first (`fastArrayPop`: `!= 2` → `"fastArrayPop requires exactly two arguments"`; `fastArrayLength`/`objectKeys`/`objectValues`/`objectEntries`: `!= 1` → `"<name> requires exactly one argument"`).
   - Otherwise reject safely via `stageError(call->getSourceRange(), "<name> cannot be used in untyped mode")` and return `ExprVal::makeUndefined()`. This intentionally avoids emitting unchecked `vmcast<FastArray>` (`Interpreter.cpp:2760`, `HermesBuiltin.cpp:1084`) or asserting on `flow::ClassType` in untyped code (matching `extern_c`'s rejection in legacy mode).
8. **All other `$SHBuiltin.<name>(...)`** (including unknown names, `c_native_runtime`, and `?fastArrayPush`):
   - `stageError(call->getSourceRange(), "unknown SH builtin call")`, return `ExprVal::makeUndefined()`.

*(Note: `SemanticResolver` only creates `SHBuiltinNode` inside `CallExpression._callee` when `_callee` is a non-computed `MemberExpression` with identifier `_property` (`SemanticResolver.cpp:1210-1227`). Any stray `SHBuiltinNode` reaching `genExpr` hits the staged `"Invalid expression encountered"` error.)*

### 3.2 Iterative Long `+`/`-` and `=` Chains & Fatal Prepass Depth Propagation

#### 3.2.1 Linearize `+`/`-` and `=` chains in `DirectTreeWalker::visit` (`DirectBCGen.cpp:153-202`)
`SemanticResolver.cpp:428-478` iteratively linearizes left-nested `BinaryExpression` chains (`+`, `-`) up to `MAX_NESTED_BINARY` (30,000) and right-nested `AssignmentExpression` chains (`=`) up to `MAX_NESTED_ASSIGNMENTS` (30,000), without consuming `RecursionDepthTracker` frames.

Update `DirectTreeWalker::visit(ESTree::Node *node)` so it handles the exact same two chain forms iteratively (without decrementing `RecursionDepthTracker` per link):
- **`BinaryExpressionNode` with `_operator == "+" || "-"`** (when `_left` is also a `BinaryExpressionNode` with `_operator == "+" || "-"`):
  Collect the left spine into a `llvh::SmallVector<ESTree::BinaryExpressionNode *, 32>` `chain` (innermost first, matching `linearizeLeft`), apply `onEnter` for each node if `hotMask_` tests `BinaryExpression`, visit `chain[0]->_left`, then for each `e` in `chain` visit `e->_right` (honoring `*stopFlag_` and `onLeave` if set).
- **`AssignmentExpressionNode` with `_operator == "="`** (when `_right` is also an `AssignmentExpressionNode` with `_operator == "="`):
  Collect the right spine into a `llvh::SmallVector<ESTree::AssignmentExpressionNode *, 32>` `chain` (outermost first, matching `linearizeRight`), apply `onEnter` if `hotMask_` tests `AssignmentExpression`, visit `e->_left` for each `e` in `chain`, then visit `chain.back()->_right` (honoring `*stopFlag_` and `onLeave`).

Because ALL Direct prepasses (`prepassEnvScopes`, `collectSubtreeScopes`, `walkWithLoopEnvs`, `buildGeneratorLayout`, `collectSubtreeHomeObjs`, `collectLocalMutations`, `treeDoesNotCapture`) share `DirectTreeWalker`, every prepass automatically handles 30,000-link `+`/`-` and `=` chains without hitting `kASTMaxRecursionDepth`!

#### 3.2.2 Iterative `tryEvalConstExpr` (`DirectFuncEmitter.cpp:5257`) & `genAssignmentExpr` (`DirectFuncEmitter-expr.cpp:2038`)
1. **`tryEvalConstExpr` (`DirectFuncEmitter.cpp:5257-5264`):** `genBinaryExpr` calls `tryEvalConstExpr` (`DirectFuncEmitter-expr.cpp:1171`) BEFORE calling `linearizeLeft` (`:1214`). On a 30,000-link `x + 1 + 2 + ...` chain, recursive `tryEvalConstExpr(bin->_left)` overflows the native stack! Fix: for `BinaryExpression` with `+`/`-` whose `_left` is also a `+`/`-` `BinaryExpression`, walk the left spine iteratively via `linearizeLeft` (returning `false` immediately on the first non-const operand, and folding left-to-right iteratively when all operands are const).
2. **`genAssignmentExpr` (`DirectFuncEmitter-expr.cpp:2038-2100`):** When `opStr == "="` and `ae->_right` is ALSO an `AssignmentExpressionNode` with `_operator == "="`:
   - Keep the existing recursive destination-driven fast path for short chains (depth `<= 64`, e.g., `a = b = x + y` still computes directly into `b`'s local register with zero extra `Mov`).
   - Once chain depth exceeds 64 (or when `linearizeRight(ae, {"="})` produces `chain.size() > 64`), emit iteratively:
     - Pre-pass LHS left-to-right: for each `e` in `chain`, if `e->_left` is a `PatternNode`, record a pattern entry; else compute `createLRef(e->_left, chainMutations)` where `chainMutations` is computed once over the chain whenever any non-identifier LHS exists (for `IdentifierNode` LHS, `laterMutations` is empty and `DirectLRef` allocates **zero** temp registers, so `a = a = ... = 0` with 30,000 links uses O(1) registers and O(1) C++ stack frames!).
     - Evaluate `chain.back()->_right` ONCE, passing `nameHint` from `chain.back()->_left` when it is an `IdentifierNode` (matching `ESTreeIRGen-expr.cpp:3174-3175` so `a = ... = f = function() {}` still infers `f.name === "f"`), and copying a mutable local RHS to a temp so earlier stores cannot clobber the value propagated to outer targets.
     - Store right-to-left (`i = chain.size()` down to `1`): emit `emitDestructuringStore` or `storeLRef` + `releaseLRef` for each link!
     - Return the stored value (moved into `dstReg` if requested).

#### 3.2.3 Fatal Prepass Failure Propagation (`DirectFuncEmitter.cpp`, `DirectFuncEmitter-gen.cpp`)
1. Change `prepassEnvScopes()` from `void` to **`bool`** (returns `false` on any fatal prepass error such as unexpected `recursionDepthExceeded`).
2. Emit fatal prepass errors **directly** to `context_.getSourceErrorManager().error(...)` (NOT `stageError`, because `resetForAttempt` clears `stagedDiags_` at `DirectFuncEmitter.cpp:906`!).
3. Wire `onDepthExceeded` on ALL prerequisite prepass walkers (`prepassEnvScopes`, `collectSubtreeScopes`, `walkWithLoopEnvs`, `buildGeneratorLayout`'s inner-AST walk at `DirectFuncEmitter-gen.cpp:382-433`, and `collectSubtreeHomeObjs`), setting a `bool prepassFailed = false` stop flag, emitting `"Too many nested expressions/statements/declarations"`, and returning `false` before proceeding.
4. In `DirectFuncEmitter::emit()` (`DirectFuncEmitter.cpp:498-503`):
   ```cpp
   if (!prepassEnvScopes())
     return nullptr;
   ```
   and in `buildGeneratorLayout()` (`DirectFuncEmitter-gen.cpp:271-445`):
   ```cpp
   if (!prepassEnvScopes())
     return false;
   // ... and after walkInnerAst():
   if (prepassFailed)
     return false;
   ```
   so `emitFunctionBody()` **never** runs with incomplete `classMetaMap_`, `loopEnvInfo_`, `cleanupSlots`, or `declStorage_`.
5. Keep conservative `onDepthExceeded` handlers in analysis helpers (`treeDoesNotCapture` returning `false` = may capture, `collectLocalMutations` setting `allMutated = true`) — those are sound over-approximations and must never become compile errors.

### 3.3 Staged Unsupported-AST Errors, Dead-Branch Elimination, and Overwritten Accessors
1. **`DirectFuncEmitter::genExpr` (`DirectFuncEmitter-expr.cpp:560`):**
   Replace `llvm_unreachable(...)` with:
   ```cpp
   stageError(node->getSourceRange(), "Invalid expression encountered");
   return ExprVal::makeUndefined();
   ```
   Using `stageError` ensures a normal→wide retry (`DirectFuncEmitter.cpp:522-533`) discards the normal attempt's staged diagnostic and emits the error exactly once (preserving diagnostic order with any earlier staged TDZ errors).
2. **`DirectFuncEmitter::genStatement` (`DirectFuncEmitter-stmt.cpp:84`):**
   Replace `llvm_unreachable(...)` with:
   ```cpp
   stageError(stmt->getSourceRange(), "invalid statement encountered.");
   return;
   ```
   *(Parameter name is `stmt` at `DirectFuncEmitter-stmt.cpp:18`.)*
3. **Remove constant-condition branch elimination in `genIfStatement` and dead `while (0)` elimination in `genWhileStatement`:**
   - Remove `DirectFuncEmitter-stmt.cpp:257-273` (`if (tryEvalConstExpr(ifStmt->_test, cv))` skip) and `DirectFuncEmitter-stmt.cpp:328-334` (already dead code because `SemanticResolver.cpp:659` assigns every `while` loop a label index, defeating `!loop->isLabelIndexSet()`).
   - Remove the now-unused `DirectFuncEmitter::subtreeHasFunctionDeclOrPromoted` (`DirectFuncEmitter.cpp:5393-5432`) and its declaration.
   - `genIfStatement` now always emits `genCondBranch(ifStmt->_test, ...)` and both arms (matching `ESTreeIRGen-stmt.cpp:268-289`). Because `genCondBranch` already folds constant tests (`DirectFuncEmitter-expr.cpp:297-315`) to an unconditional jump around the dead arm, runtime execution never executes the dead arm while every eager nested function, class, static block, TDZ read, warning, and `import("x")` inside the dead arm is validated identically to IRGen (and lazy stubs inside dead arms stay lazy!).
4. **Validate overwritten eager object-literal accessors on computed/spread objects (`DirectFuncEmitter-expr.cpp:3216-3305`):**
   - Matching IRGen (`ESTreeIRGen-expr.cpp:2479-2509`), plain objects without computed keys or spreads (`segmentMaps.size() == 1`, evaluated **after** scanning all properties so later computed keys/spreads are accounted for) continue to skip overwritten accessors so valid code like `({ get a() { return import("x"); }, a: 0 })` and `({ get a() { y; let y = 1; }, a: 0 })` still compiles cleanly with zero dead functions.
   - Always record overwritten eager (`!isLazyFunctionBody`) accessors from `PropInfo::setValue`/`setGetter`/`setSetter` during the property scan, then **only if `segmentMaps.size() > 1`** (Direct's exact equivalent of `hasComputedOrSpread`), reserve/enqueue them through the existing child-function helper keyed by `compiledChildIDs_` (without emitting a dead `CreateClosure`), so normal→wide retry never enqueues a discarded accessor twice and lazy stubs remain deferred.

### 3.4 Failure Propagation & Rollback Invariants
1. **Safe diagnostic retrieval (`HBC.cpp:210-215`, `HBC.cpp:612-618`, `BCProviderFromSrc.cpp:265-285`):**
   - `SimpleDiagHandler::getErrorString()` asserts `haveErrors()` (`SimpleDiagHandler.cpp:27-31`).
   - In `HBC.cpp`, ALWAYS check `outputManager.haveErrors()` before calling `outputManager.getErrorString()` (matching `SimpleDiagHandler::getErrorString()`'s exact precondition), falling back to a literal message (`"Direct lazy bytecode generation failed"` / `"Direct eval bytecode generation failed"`) if `!outputManager.haveErrors()`.
   - In `BCProviderFromSrc.cpp`, check `context->getSourceErrorManager().getErrorCount() > 0` (fresh `Context` per call) before calling `getErrorString()`, falling back to `"Direct bytecode generation failed"`.
   - In `generateBytecodeModuleForEvalDirect` (`DirectBCGen.cpp:1396-1410`), emit an explicit error (`context->getSourceErrorManager().error(program->getStartLoc(), "Unable to find scope data for function in eval")`) when `stoppedEntry == nullptr` before returning `nullptr`.
2. **No silent fallthrough to IR:**
   - In `BCProviderFromSrc::create` (`BCProviderFromSrc.cpp:250-286`): `tryDirect = compileFlags.directBCGen && !runOptimizationPasses;`. When `tryDirect` is true, if `!BM` or `errorCount() > 0`, return `{nullptr, err}` immediately — never fall through to `generateIRFromESTree`.
   - In `CompilerDriver.cpp:2156-2238`: when `tryDirect` is true, if `!bm` or `errorCount() > 0`, print error count and return `ParsingFailed` — never fall through to `generateIRFromESTree`.
3. **Null-AST check after `transformASTForCompilation` (`StripTS` failure) at ALL 5 call sites:**
   - `transformASTForCompilation` returns raw `ESTree::Node *` (`nullptr` on non-erasable TS error in `StripTS.cpp:192-196,229-234`), which when assigned into `llvh::Optional<ESTree::Node *>` leaves the `Optional` engaged with a null pointer!
   - Fix all 5 sites (`BCProviderFromSrc.cpp:224-230`, `HBC.cpp:165-177`, `HBC.cpp:272-283`, `HBC.cpp:487-495`, and `HBC.cpp:716-728`) to capture raw `ESTree::Node *transformed = hermes::transformASTForCompilation(...)` and check `if (!transformed)` before casting/resolving.
4. **Transactional rollback scope (documented accurately):**
   - On any failed Direct batch (eager, lazy, or eval), `rollbackDirectBatchTransaction(bm, tx)` restores `bm`'s function count (`truncateFunctions`), literal value buffer, object key buffer, object shape table (`restoreLiteralBuffers`), and `StringSwitchImm` count (`truncateStringSwitchImm`), and discards all staged functions, sources, and debug info.
   - In `generateBytecodeFunctionLazyDirect`, `rollbackScopeTableEntries(*scopeTable, scopesBefore)` (`DirectBCGen.cpp:531-562,1372-1376`) is preserved unchanged, restoring `scopes`, `declSlots`, `privateDecls`, and `primaryScopeID`.
   - Module-wide interned pools (string table, BigInt table, RegExp table, template-site ID counter) are intentionally monotonic append-only pools across lazy compilation, matching IR lazy compilation; rollback preserves already-committed function/literal references to them without corruption.

### 3.5 CLI & Entry-Point Routing (`CompilerDriver.cpp`, `HBC.cpp`, `BCProviderFromSrc.cpp`)
1. **`CompilerDriver.cpp`:**
   - Remove `-Xdirect-force-fallback-generators` (`cl::ForceDirectFallbackGenerators`, `:158`, `:2150-2153`).
   - Keep `shouldUseDirectBCGen()` (`:2482-2493`) clean for `RuntimeConfig::withDirectBCGen` (`tools/hermes/hermes.cpp:144,245`) and gate non-JS parser modes cleanly at the compilation site (`CompilerDriver.cpp:2156`):
     ```cpp
     bool hasNonJSSyntaxFlags = false;
     #if HERMES_PARSE_FLOW
     hasNonJSSyntaxFlags |= context->getParseFlow();
     #endif
     #if HERMES_PARSE_JSX
     hasNonJSSyntaxFlags |= context->getParseJSX();
     #endif
     #if HERMES_PARSE_TS
     hasNonJSSyntaxFlags |=
         (context->getParseTS() && !context->getTransformTS());
     #endif
     const bool tryDirect = shouldUseDirectBCGen() &&
         !context->getUseCJSModules() && !hasNonJSSyntaxFlags;
     ```
     *(Verifies exact APIs: `Context::getParseFlow()` returns `bool` at `Context.h:445`; `cl::JSX` is under `#if HERMES_PARSE_JSX` at `CompilerDriver.cpp:530` with CLI flag `-parse-jsx` at `:532`; Flow flags under `#if HERMES_PARSE_FLOW` at `:536-562`; TS flags under `#if HERMES_PARSE_TS` at `:565-576`. Preserves `-Od -parse-flow` routing to unoptimized IR in `test/BCGen/HBC/Direct/od-flag.js` Section 5 while `shouldUseDirectBCGen()` continues to configure `withDirectBCGen` for top-level source execution in `tools/hermes/hermes.cpp:144,245`, distinct from `runtime.directEval` which controls runtime `eval()`/`new Function()` at `lib/VM/JSLib/eval.cpp:50`.)*
   - Remove `fallbackMod` (`:2175`); pass `nullptr` for `CompilationData::M` (`:2195,2206`).
2. **`HBC.cpp`:**
   - **`compileLazyFunction` Direct path (`:193-222`):** remove `fallbackMod` lookup and `provider->setModule(fallbackMod)`.
   - **`compileLazyFunction` IR path (`:227-355`):** add `#ifdef HERMES_ENABLE_DIRECT_BCGEN` guard around `assert(!bcModule->isDirectMode() && "Direct BytecodeModule cannot contain IR lazy functions");` BEFORE accessing `lazyFunc.getFunctionIR()` at `:227` (since `isDirectMode()` is declared under `#ifdef HERMES_ENABLE_DIRECT_BCGEN` at `Bytecode.h:381-390`), and delete the mixed Direct+IR fallback block (`:294-350`).
   - **`evalInEnvironment` Direct path (`:505-634`):** delete the standalone eval-root IR fallback block (`:509-595`) and `evalFallbackMod` (`:600`), passing `nullptr` for `CompilationData::M`.
   - **`getVariableInfoAtDepth` (`:1179-1296`):** keep the Direct metadata lookup (`:1186-1217`), delete the mixed-ancestor `isBridgedFromDirect()`/`getBridgeScopeTable()`/`getBridgeScopeID()` branch (`:1219-1273`), and fall straight through to the standard IR `VariableScope` walk (shared with the `#else` branch!).
   - Remove `#include "hermes/IR/IRBuilder.h"` from `HBC.cpp` if unused after removing `:546`.

### 3.6 Complete Deletion Inventory (Bridge & IR Coupling)

1. **`include/hermes/BCGen/HBC/DirectBCGen.h`:**
   - Remove `#include "hermes/IR/IR.h"`, `#include "hermes/IRGen/IRGen.h"`.
   - Remove `isDirectBCFunctionSupported`, `buildDirectIRBridge`, `DirectGeneratorMode`, `setDirectGeneratorModeForTest`, `getDirectGeneratorModeForTest`, `recordDirectFallbackReservation`, `setFailOnFallbackRootIndexForTest`, `getFailOnFallbackRootIndexForTest`, `DirectBatchStats::fallbackReservations`.
   - Drop `Module *fallbackMod` from `commitDirectBatchTransaction` / `rollbackDirectBatchTransaction` and `std::shared_ptr<Module> *` from `generateBytecodeModuleDirect` / `generateBytecodeFunctionLazyDirect` / `generateBytecodeModuleForEvalDirect`.
2. **`include/hermes/BCGen/HBC/DirectMeta.h`:**
   - Remove forward decls `class Module; class Function; class VariableScope;`.
   - Remove `ScopeEntry::lexScopes`, `OwnedBridgeScope`, `fallbackModule`, `ownedBridgeScopes`, custom `~DirectScopeTable()` (defaulted).
   - Remove `StagedFunction::retainedIR`, `DirectPendingFallback`, `pendingFallbacks`, `reservedFallbackFuncIDs`, `batchFallbackIRFuncs`.
3. **`lib/BCGen/HBC/DirectBCGen/DirectBCGen.cpp`:**
   - Remove `#include "../BytecodeGenerator.h"`, `#include "hermes/IR/IR.h"`, `#include "hermes/IR/IRBuilder.h"`, `#include "hermes/IRGen/IRGen.h"`.
   - Delete `bridgedDeclObeysTDZ`, `resolveBridgedSlotRef`, `getOrCreateFallbackModule`, `compilePendingFallbacks`, `unwindOwnedBridgeScopes`, `isDerivedConstructorScopeEntry`, `buildDirectIRBridge`, `isDirectBCFunctionSupported`, `DirectScopeTable::~DirectScopeTable()`, and all fallback test hooks.
   - Simplify `executeDirectBatch`, `generateBytecodeFunctionLazyDirect`, and `generateBytecodeModuleForEvalDirect` (preserving `rollbackScopeTableEntries`).
4. **`lib/BCGen/HBC/DirectBCGen/DirectFuncEmitter.cpp` & `DirectFuncEmitter-class.cpp`:**
   - Remove `!isDirectBCFunctionSupported(fn)` from `objectNeedsHomeObject` (`:187`), remove fallback branches at `DirectFuncEmitter.cpp:3955` and `DirectFuncEmitter-class.cpp:264`, remove `entry.lexScopes.push_back(...)` (`:1663,1777,1857,2016`), and remove `subtreeHasFunctionDeclOrPromoted` (`:5393-5432`).
   - Add local `FUNC_HEADER_FIELDS` loop-depth width extraction + `static_assert(fLoopDepthWidth < 32 && sema::kMaxFunctionLoopDepth == ((uint32_t{1} << fLoopDepthWidth) - 1), ...)` in `DirectFuncEmitter.cpp` (keeping `BytecodeGenerator.cpp:139-142` intact for `BytecodeGenerator.cpp:155`).
5. **`include/hermes/IR/IR.h` & `lib/IR/IR.cpp`:**
   - Delete all Direct-bridge `#ifdef HERMES_ENABLE_DIRECT_BCGEN` additions: `DirectBridgeCache`, `directBridgeCache_`, `getOrCreateDirectDummyTopLevel`, `eraseFunctionFromAnyList`, `unpinAndDestroyScopeIfUnused`, `getOrCreateDirectBridgeCache`, `getDirectBridgeCache`, `lookupBridgedScope/Decl/Private`, `VariableScope::pinned_`/`isBridgedFromDirect_`/`bridgeScopeTable_`/`bridgeScopeID_`/`assignFixedSlotIndices`/`setPinned`/`setBridgedFromDirect`, `Module::assignFixedSlotIndices`, and `#include "hermes/IR/IRBuilder.h"` in `IR.cpp`.
   - Keep the `#else` half at `IR.cpp:1196-1200` (`if (!varScope->hasUsers())`).
6. **`include/hermes/IRGen/IRGen.h`, `lib/IRGen/IRGen.cpp`, `lib/IRGen/ESTreeIRGen.h`, `lib/IRGen/ESTreeIRGen.cpp`, `lib/IRGen/ESTreeIRGen-func.cpp`:**
   - Delete `DirectFallbackCapturedState`, `generateDirectFallbackFunctionIR`, `doDirectFallbackFunction`, `curBridgeParentVarScope_`, `bridgedPrivateTable_`, `bridgedPrivateLookup_`, `bridgedStoppedVarScope` (`IRGen.h:126`, `ESTreeIRGen.h:733`, `ESTreeIRGen.cpp:231-251`), `outCreatedFuncs` (`IRGen.h:106`, `ESTreeIRGen.h:762`, `ESTreeIRGen.cpp:358`), and `DirectBridgeCache` lookups (`ESTreeIRGen.h:2127-2240`, `ESTreeIRGen-func.cpp:1075`).
   - Update stale `"or null when enclosed by a Direct function"` comment at `ESTreeIRGen-func.cpp:675-677` (retaining the null-safe `parentScope ? ... : nullptr` check for top-level IR generators if needed).
   - Keep the `#else` half at `ESTreeIRGen.cpp:237-251`.
7. **`lib/BCGen/HBC/ISel.{h,cpp}` & `lib/BCGen/HBC/BytecodeGenerator.{h,cpp}`:**
   - Delete `DirectBatchTransaction *tx` staging in `ISel.{h,cpp}` and `BytecodeGenerator.{h,cpp}`, `generateFallbackFunctions`, and `preserveStringIDs` checks.
   - Keep the `#else` halves at `ISel.cpp:759-768` and `BytecodeGenerator.cpp:174-178,475-479`.
8. **`include/hermes/Utils/Options.h`, `include/hermes/BCGen/HBC/Bytecode.h`, `include/hermes/BCGen/HBC/BCProviderFromSrc.h`:**
   - Delete `BytecodeGenerationOptions::preserveStringIDs` (`Options.h:98`), `BytecodeFunction::releaseFunctionIR()` (`Bytecode.h:173`), and `BCProviderFromSrc::setModule()` (`BCProviderFromSrc.h:222`).
9. **`lib/CMakeLists.txt`:**
   - **Keep** `target_compile_definitions(hermesFrontend_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)` (`lib/CMakeLists.txt:66-68`) because `lib/IRGen/` includes `include/hermes/Sema/SemContext.h`, whose struct layouts depend on `HERMES_ENABLE_DIRECT_BCGEN` (`SemContext.h:208,271,382,754`) — dropping that definition would create an ODR mismatch if global `add_definitions` were ever removed!
10. **N-API comments:** Update stale fallback-to-IR comments in `API/napi/hermes_napi.h:198` and `API/napi/hermes_napi_compile.h:31`.

---

## 4. Complete Test Migration and Verification Matrix

### 4.1 Complete Inventory of Affected Existing Tests
Every file and test touching deleted symbols is accounted for:

- **Lit tests (`test/BCGen/HBC/Direct/`):**
  - `force-fallback-generators-flag.js` → **Rename** to `generator-nonsimple-arguments.js` and **keep** the native eager, lazy, and `-dump-bytecode` (`ReifyArgumentsStrict` + `arguments.callee` `TypeError`) RUN lines (dropping only the 3 `-Xdirect-force-fallback-generators` RUN lines).
  - `ir-fallback-bridge.js` → Drop the 2 `-Xdirect-force-fallback-generators` RUN lines; keep native `-Od -eager` and `-Od -lazy`.
  - `classes-lazy-and-fallback.js` → Drop the 2 `-Xdirect-force-fallback-generators` RUN lines; keep all 4 native eager/lazy/`-Xg3` RUN lines.
  - `lazy-direct.js` → Drop the 1 `-Xdirect-force-fallback-generators` RUN line; keep native `-Od -lazy`.
- **`unittests/BCGen/DirectInfraTest.cpp`:**
  - **Delete bridge-only fixtures** (testing deleted IR-bridge APIs):
    - `VariableScopeAssignFixedSlotIndices` (`:147`)
    - `AssignFixedSlotIndicesPreservesVariableScopesInvariant` (`:188`)
    - `ModuleUnpinAndDestroyScopeIfUnused` (`:215`)
    - `ModuleEraseFunctionFromAnyListAndBridgeCache` (`:248`)
    - `SemContextDirectScopeTableTeardownErasesBridgeCache` (`:592`)
    - `GetVariableInfoAtDepthIRBridgedToDirectScopeTable` (`:899`)
    - `DirectBridgeCachePrivateEntriesAndDerivedThis` (`:1670`)
  - **Trim / convert surviving fixtures (preserving every non-bridge assertion!):**
    - `BytecodeModuleLiteralBufferAppendHelpers` (`:543`): remove the single `preserveStringIDs` reference while keeping all literal-buffer append/snapshot/restore checks.
    - `FallbackBatchRollbackAndFuncIDReuse` (`:1402`) → **Convert** to `DirectBatchRollbackReusedFuncIDSourceAndDebugInfo`: trigger native late-child rollback via a TDZ error in child `C2` after `C1` emits functions, literals, debug info, and `StringSwitchImm`, then compile sibling `P2`/`C3` and assert the reused funcID's exact source text, decoded debug line/column, and cached error — preserving every assertion from `:1483-1530`!
    - `DirectScopeTablePrivateDeclsRollback` (`:1571,1585`): remove the 2 `entry.lexScopes` lines; keep all native `scopes`, `declSlots`, `privateDecls`, and `primaryScopeID` rollback assertions!
    - `LazyAsyncGeneratorHeaderKindAndFallbackStats` (`:1938`) → Rename to `LazyAsyncGeneratorHeaderKind`, drop Part 2 (`ForceFallback`), keep Part 1 (`FuncKind::Async` / `FuncKind::Generator` lazy stubs).
    - `NativeGeneratorHeadersRetriesAndSlotBounds` (`:2076`): remove deleted `DirectGeneratorMode` / `fallbackReservations` references; preserve the existing eager, non-debug configuration for all 65,536-slot boundary and register-pressure subtests so debug hidden slots (`new.target`/`arguments`) do not alter slot counts.
    - `NativeGeneratorBatchRollbackAndFuncIDReuse` (`:2379`), `NativeGeneratorZeroFallbackCompileProof` (`:2488`): remove deleted `DirectGeneratorMode` / `setFailOnFallbackRootIndexForTest` / `fallbackReservations` references; preserve the `{false, true}` eager/lazy loop at `:2522` (with explicit small lazy thresholds so stubs are verified to exist) and assert `bm.isDirectMode() && provider->getModule() == nullptr` in retained `debug = true` and `lazy = true` runs (both before and after lazy compilation).
- **`unittests/API/DebuggerTest.cpp`:**
  - **Delete bridge-only fixture:** `StandaloneEvalRootIRFallbackWithLazyMethod` (`:2181`), after porting BOTH its `done === false` assertion AND its non-generator `lazyMethod()` check (`:2221-2227,2301-2307`) into `StandaloneEvalRootNativeWithLazyMethod`!
  - **Convert to pure native Direct (preserving EVERY `toString()`, breakpoint, eval, and teardown assertion!):**
    - `SmartCompilationFallbackRollbackAndReuse` (`:1856`) → **Convert** to `SmartCompilationNativeRollbackAndReuse`: replace injected fallback failure with a native late-child TDZ failure (`C1` allocates literals + debug + source, `C2` fails), then assert `toString()` and an actual breakpoint resolution & hit on the reused funcID (`C3`)!
    - `IRFallbackAsyncGeneratorInspectionAndEvalUnderDirectAncestors` (`:1960`) → `NativeAsyncGeneratorInspectionAndEvalUnderDirectAncestors` (remove `ForceFallback` & `fallbackReservations`, keep both inspection pauses with 2 evals each).
    - `DirectRootEvalWithNestedIRFallbackStandaloneTeardown` (`:2407`) → `DirectRootEvalWithNestedGeneratorStandaloneTeardown` (remove `ForceFallback` & `fallbackReservations`).
    - `DirectClassBaseAndDerivedConstructorEvalInFrame` (`:2758`), `DirectClassPrivateEvalDirectAndIRFallback` (`:3032` → `DirectClassPrivateEvalInFrame`): remove `ForceFallback` & `fallbackReservations`, keep full native class constructor & private-member debugger eval coverage.
    - `NativeGeneratorAndAsyncTask2Execution` (`:3333`), `NativeGeneratorCleanupTask3Execution` (`:3490`), `NativeYieldStarAwaitForAwaitTask4Execution` (`:3684`), `ZeroFallbackEagerAndLazyExecutionProof` (`:3887`), `StandaloneEvalRootNativeWithLazyMethod` (`:4265`, adding `done === false` and non-generator `lazyMethod()` checks), and Part 3 (`:4630`) + Part 4 (`:4638`, converted to native Direct lazy rollback preserving live `{alpha: 10, beta: 20}` literals and throwing `SyntaxError`) of `GeneratorDetailedStepColumnBraceArrowAndAsyncBreak`: remove deleted `DirectGeneratorMode` / `setFailOnFallbackRootIndexForTest` / `fallbackReservations` references.

### 4.2 New Tests Added (Checking Failure Modes per `DESIGN-PRINCIPLES.md` #6)
1. **`test/BCGen/HBC/Direct/shbuiltin.js`:**
   - Tests `$SHBuiltin.call(fn, thisArg, ...args)` (including suffix-mutation `$SHBuiltin.call(f, null, (f = g, 1))`, generators/async functions with `yield`/`await` in args, `eval()`, `new Function()`, and lazy functions), `$SHBuiltin.c_null()`, `$SHBuiltin.moduleFactory(0, function() { ... })`, `$SHBuiltin.export(...)`, and `$SHBuiltin.import(0, "x", fallback)` under `-Od -eager` and `-Od -lazy`.
   - Tests exact error diagnostics for `$SHBuiltin.call()` (<2 args), `$SHBuiltin.call(f, null, ...a)` (spread), `$SHBuiltin.extern_c(...)` (`"extern_c cannot be used in legacy mode"`), `$SHBuiltin.import(0, "x")` (2 args outside export), `$SHBuiltin.fastArrayPop(a)` (arity) and `$SHBuiltin.fastArrayPop([], 1)` (untyped rejection), `$SHBuiltin.fastArrayLength()` (arity) and `$SHBuiltin.fastArrayLength([])` (untyped rejection), `$SHBuiltin.objectKeys()` (arity) and `$SHBuiltin.objectKeys({})` (untyped rejection), and `$SHBuiltin.unknown()` (`"unknown SH builtin call"`).
2. **`test/BCGen/HBC/Direct/deep-chains.js`:**
   - Tests 1,500-link `+`/`-` chains (`x + 1 + 2 + ...` and `(class {}) + 1 + ...`) and 1,500-link `=` chains (`a = a = ... = 0`, plus member-expression chain `o.a = o.b = ... = 1` and pattern head) under `-Od -eager`, `-Od -lazy`, `eval()`, and `new Function()` — exceeding `kASTMaxRecursionDepth` (512/1024) while matching `-O0` output.
   - Tests short `a = b = x + y` assignment bytecode (verifying no extra `Mov` regression) and a 30,001-link chain verifying clean `"Too many nested"` diagnostic without crash.
3. **`test/BCGen/HBC/Direct/unsupported-ast-errors.js`:**
   - Tests `import("x")`, `if (false) { import("x"); }`, `if (false) { (() => import("x"))(); }`, `if (false) { class C { static { import("x"); } } }`, `({ get a() { return import("x"); }, a: 0, ["b"]: 1 })`, `({ get a() { return import("x"); }, a: 0, ...{} })`, `function f() { if (false) { x; } let x = 1; } f();` (with `-Xenable-tdz -Xes6-block-scoping`), `with ({}) {}`, `import.meta`, `using x = {}`, `++f()`, `export default 1`, `import x from "y"` under `-Od -eager` and `-Od -lazy`, plus `eval()`, `new Function()`, and lazy function containing `import("x")` throwing `SyntaxError` on first call.
   - Verifies plain-object overwritten accessors `({ get a() { return import("x"); }, a: 0 })` and `({ get a() { y; let y = 1; }, a: 0 })` (with `-Xenable-tdz`) still **compile cleanly** (matching IRGen).
   - Tests wide-mode retry with `import("x")` before a call with 260 independently materialized `one()` arguments, confirming exact single error emission (not doubled by retry!).
   - Tests `-Od -transform-ts -lazy` on non-erasable TS (`function f() { enum E { A } } f();`) confirming clean `SyntaxError` without null-pointer crash.
4. **`DirectInfraTest.DirectModeZeroIRAndUnsupportedErrors` (`unittests/BCGen/DirectInfraTest.cpp`):**
   - Uses a `#ifndef NDEBUG` atomic test-only IR-entry counter (`getIRGenEntryCountForTest()` / `resetIRGenEntryCountForTest()`, incremented inside **`ESTreeIRGen::ESTreeIRGen()`** at `lib/IRGen/ESTreeIRGen.cpp:122-134` so EVERY IR entry point — including top-level, lazy, eval, and any restored per-function fallback — increments it!). First asserts a **positive control** (`directBCGen = false` increments the counter `> 0`), then asserts `== 0` (guarded by `#ifndef NDEBUG`) across ALL Direct positive and negative tests.
   - Verifies with `debug = true` and `lazy = true` (explicit small thresholds `preemptiveFileCompilationThreshold = 100`, `preemptiveFunctionCompilationThreshold = 150`, asserting lazy stubs exist before invocation!) that `BCProviderFromSrc::create` with `directBCGen = true` returns `bm->isDirectMode() == true`, `provider->getModule() == nullptr`, and `irGenEntries == 0` both before AND after lazy compilation across regular functions, classes, generators, async functions, `for await`, and `$SHBuiltin.call`.
   - Verifies negative cases (`import("x")`, `if (false) { import("x"); }`, `({ get a() { return import("x"); }, a: 0, ["b"]: 1 })`, `with ({}) {}`, `import.meta`, `using x = {}`, wide-mode `import("x")` inside a generator outer default parameter with 260 `one()` args using a custom `DiagHandlerTy` recording EVERY diagnostic so we assert `outerWideRetries == 1 && allErrors.size() == 1`, `eval()`, `new Function()`, debugger `evalInFrame()`, invalid `directScopeID == 0`, and non-erasable TS in `-transform-ts` lazy/eval) ALL fail cleanly with `irGenEntries == 0` and without asserting on `SimpleDiagHandler::getErrorString()`.
   - Verifies failed lazy class compilation rolls back `DirectScopeTable` (`scopes`, `declSlots`, `privateDecls`, `primaryScopeID`) and `BytecodeModule` (`numFunctions`, literal buffers, shape table, `StringSwitchImm`) cleanly so a subsequent sibling compiles and executes with live literals intact.
5. **Computed-key ordering regression (`test/BCGen/HBC/Direct/objects-and-arrays.js` or `unsupported-ast-errors.js`):**
   - Verifies `({ [key]: log.push("value") })` preserves ECMAScript key-before-value `ToPropertyKey` ordering.

### 4.3 Verification & Measurement Gates
- **Directional dependency checks:**
  - Zero `#include "hermes/IR/`, `#include "hermes/IRGen/`, or `#include "../BytecodeGenerator.h"` in `include/hermes/BCGen/HBC/Direct*.h` and `lib/BCGen/HBC/DirectBCGen/*`.
  - Zero `#ifdef HERMES_ENABLE_DIRECT_BCGEN` remaining in `include/hermes/IR/`, `lib/IR/`, `include/hermes/IRGen/`, `lib/IRGen/`, `lib/BCGen/HBC/ISel.*`, `lib/BCGen/HBC/BytecodeGenerator.*`, and `include/hermes/Utils/Options.h`.
- **Correctness suites:**
  - `buck2 test fbsource//xplat/static_h:testsuite_tests_direct fbsource//xplat/static_h:testsuite_tests_direct_lazy` (full Direct eager & lazy test262/mjsunit suites — now structurally guaranteed zero IR fallback)
  - `buck2 test fbsource//xplat/static_h:HermesUnitTests`
  - `buck2 run fbsource//xplat/static_h:lit`
  - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:lit` (interpreter + `-Xjit=force`)
  - CMake ASan+Debug+Debugger+JIT: `HermesBCGenTests`, `APITests`, Direct + JIT lit, `od-flag.js`
  - CMake `HERMES_ENABLE_DIRECT_BCGEN=OFF`: `HermesBCGenTests`, `APITests`, `APILeanTests`, `check-hermes`
- **Release `.text` & Callgrind gate (vs pinned `557c0d5c50ca` baseline):**
  - Measure `.text`, stripped binary size, and Callgrind `Ir` on `HERMES_ENABLE_DIRECT_BCGEN=ON` and `OFF`.
