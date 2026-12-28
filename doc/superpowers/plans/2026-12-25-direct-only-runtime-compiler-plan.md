# Step 2 Implementation Plan: Direct-Only Runtime Compiler (`hermesvmdirect` / `HermesCompilerDirect`)

**Date:** 2026-12-25
**Design Spec:** `xplat/static_h/doc/superpowers/specs/2026-12-25-direct-only-runtime-compiler-design.md` (commit `0e13e235ede5`, dual-approved by Opus 5.6 and Codex)
**Base stack:** `ccb9525a4ba5` (`D141065075`)
**Bookmark:** `direct-bcgen-no-ir-runtime`

---

## Pre-Implementation Baseline (Already Captured at `ccb9525a4ba5`)

Out-of-tree Release `-O3` builds (`-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`, clang) were built and recorded in `/tmp/s2_baseline.txt` with binaries saved in `/tmp/s2_base_bins/`:
- `/tmp/sh-s2-base-on` (`-DHERMES_ENABLE_DIRECT_BCGEN=ON`) and `/tmp/sh-s2-base-off` (`-DHERMES_ENABLE_DIRECT_BCGEN=OFF`):
  - `hermes`: ON `.text=4,643,318 B` / stripped `6,177,376 B`; OFF `.text=4,305,398 B` / stripped `5,800,544 B`
  - `libhermesvm.so`: ON `.text=4,262,646 B` / stripped `5,808,976 B`; OFF `.text=3,926,838 B` / stripped `5,436,240 B`
  - `libhermesvmlean.so`: ON `.text=2,351,382 B` / stripped `3,510,680 B`
  - `hermes-jsi`: ON `.text=3,728,246 B` / stripped `4,968,536 B`; OFF `.text=3,393,254 B` / stripped `4,603,992 B`
  - `hermes-jsi-lean`: ON `.text=1,725,942 B` / stripped `2,592,400 B`
- Pinned deterministic Callgrind workloads (`/tmp/s2_bench_cmp.js` and `/tmp/s2_bench_nongen.js`) measured with `valgrind --tool=callgrind`:
  - `hermesc -Od -emit-binary` (`/tmp/s2_bench_cmp.js`): `44,597,909`
  - `hermes -Od` (`/tmp/s2_bench_nongen.js`): `23,226,767`
  - `hermes -O` (`DIRECT_BCGEN=OFF`, `/tmp/s2_bench_nongen.js`): `47,756,484`
  - `hermes-jsi` (`DIRECT_BCGEN=ON`, `/tmp/s2_bench_nongen.js`, exercises `BCProviderFromSrc::create` directly without `CompilerDriver`): `29,957,534`

Task 5 re-runs these exact workloads with identical commands and flags, requiring zero `.text` / Callgrind regression on Full `DIRECT_BCGEN=OFF` (and checking Full `ON` `hermes-jsi` / `hermes` / `hermesc` vs. baseline alongside `hermes-jsi-direct` / `libhermesvmdirect.so`).

---

## Task 1: Transitive IR, IR-Dumper, and FlowChecker Header Decoupling + Untyped `lib/Sema/` Split + Debugger Safety Guard

**Goal:** Eliminate every transitive include of `hermes/IR/IR.h`, `hermes/Utils/Dumper.h`, `hermes/BCGen/Exceptions.h`, `BytecodeGenerator.h`, and `hermes/Sema/FlowContext.h` from shared runtime headers, `lib/VM/`, `lib/AST/Context.cpp`, and untyped `lib/Sema/`; move `BCProviderFromSrc`'s two inline `Module`-dereferencing methods out-of-line so `BCProviderFromSrc.h` compiles standalone immediately; add `DebugInfo::hasScopingInfoAt()`.

### Files to create / edit
1. **`include/hermes/BCGen/FunctionInfo.h` & new `include/hermes/BCGen/FunctionInfoIR.h`:**
   - Remove `#include "hermes/IR/IR.h"` from `FunctionInfo.h`; keep `enum ProhibitInvoke { Call = 0, Construct = 1, None = 2 };` and `enum FuncKind { Normal = 0, Generator = 1, Async = 2 };` unchanged.
   - Create `include/hermes/BCGen/FunctionInfoIR.h` (including `FunctionInfo.h` and `hermes/IR/IR.h`) holding `computeProhibitInvoke(Function::ProhibitInvoke)` and `computeFuncKind(ValueKind)`.
   - Include `"hermes/BCGen/FunctionInfoIR.h"` in `lib/BCGen/HBC/BytecodeGenerator.cpp` and replace `#include "hermes/BCGen/FunctionInfo.h"` with `#include "hermes/BCGen/FunctionInfoIR.h"` in `lib/BCGen/SH/SH.cpp:14`.
2. **Add direct includes formerly masked by transitive `IR.h` & move `BCProviderFromSrc.h` inline `Module` dereferences out-of-line:**
   - `include/hermes/VM/Operations.h`: add `#include "hermes/FrontEndDefs/Typeof.h"`.
   - `lib/VM/JIT/arm64/JitEmitter.h`: add `#include "hermes/FrontEndDefs/Typeof.h"`.
   - `lib/VM/JIT/x86-64/JitEmitter.h`: add `#include "hermes/FrontEndDefs/Typeof.h"`.
   - `include/hermes/BCGen/HBC/HBC.h`: remove `#include "hermes/Utils/Dumper.h"` (`:16`); add `#include "hermes/AST/Context.h"`, `#include "hermes/Support/SourceErrorManager.h"`, `#include <functional>`.
   - `include/hermes/BCGen/HBC/BCProviderFromSrc.h`: add `#include "hermes/AST/Context.h"`. Change `CompilationData::CompilationData(...)` (`:67-89`, keeping default arguments exclusively in the header) and `bool allowPersistent() const override;` (`:195-207`) to out-of-line declarations. Define both in `lib/BCGen/HBC/BCProviderFromSrc.cpp` (initially using its existing `IR.h` include; Task 2 replaces the `M->` accesses with hooks). Preserve exact member declaration order (`astContext` before `M` and `semCtx`; `compilationData_` before `module_`).
   - `include/hermes/BCGen/SerializedLiteralGenerator.h`: add `#include <functional>`.
3. **Remove dead includes in HBC runtime files:**
   - `lib/BCGen/HBC/BytecodeStream.cpp:10`: remove `#include "hermes/BCGen/Exceptions.h"`.
   - `lib/BCGen/HBC/UniquingStringLiteralTable.cpp:10`: remove `#include "BytecodeGenerator.h"`.
4. **Decouple `lib/AST/Context.cpp` from `hermes/Utils/Dumper.h`:**
   - `include/hermes/AST/Context.h:308,600-607`: change `std::unique_ptr<irdumper::Namer> persistentIRNamer_;` to `std::shared_ptr<irdumper::Namer> persistentIRNamer_;`; inline `void clearPersistentIRNamer() { persistentIRNamer_.reset(); }`.
   - `lib/AST/Context.cpp:11,59-65`: remove `#include "hermes/Utils/Dumper.h"`, `Context::createPersistentIRNamer()`, and `Context::clearPersistentIRNamer()`.
   - `lib/Utils/Dumper.cpp`: define `void Context::createPersistentIRNamer() { persistentIRNamer_ = std::make_shared<irdumper::Namer>(true); }` in `namespace hermes` **outside** `#if !defined(NDEBUG) || !defined(HERMES_IS_MOBILE_BUILD)` (so Release mobile builds still define it if `shermes` links it; `irdumper::Namer` is declared unconditionally at `Dumper.h:106-192`).
5. **Untyped `lib/Sema/` split (`hermesSemaUntyped` vs. `hermesSema`):**
   - `include/hermes/Sema/SemResolve.h`: replace `#include "hermes/Sema/FlowContext.h"` with forward declarations (`ESTree::FunctionLikeNode`, `flow::FlowContext`, `sema::FunctionInfo`); change 4-arg `resolveAST(Context &, SemContext &, ESTree::ProgramNode *, const DeclarationFileListTy & = {})` from `inline` to an out-of-line declaration.
   - Add `#include "hermes/Sema/FlowContext.h"` explicitly to `lib/Sema/SemResolve.cpp`, `lib/CompilerDriver/CompilerDriver.cpp`, `lib/IRGen/IRGen.cpp`, and `tools/shermes/shermes.cpp`.
   - Create `lib/Sema/SemResolveUntyped.cpp` (including `"hermes/Support/PerfSection.h"`) defining:
     - `resolveAST(Context &, SemContext &, ESTree::ProgramNode *, const DeclarationFileListTy &)` — preserves `PerfSection validation("Resolving JavaScript global AST");` (`SemResolve.cpp:169`) and runs `SemanticResolver{astContext, semCtx, &ambientDecls, /* saveDecls */ nullptr, /* compile */ true, /* typed */ false}.run(root)`.
     - `resolveASTLazy(...)`, `resolveASTInScope(...)`, and `resolveASTForParser(...)`.
   - Remove `resolveASTLazy`, `resolveASTInScope`, and `resolveASTForParser` from `lib/Sema/SemResolve.cpp` (retaining 5-arg `resolveAST(..., flow::FlowContext *, ...)`, `resolveCommonJSAST`, and `semDump`).
   - `lib/Sema/CMakeLists.txt`: split into `hermesSemaUntyped` (`ASTEval.cpp`, `CheckImplicitReturn.cpp`, `DeclCollector.cpp`, `ScopedFunctionPromoter.cpp`, `SemContext.cpp`, `SemResolveUntyped.cpp`, `SemanticResolver.cpp`; `LINK_OBJLIBS hermesSupport hermesAST`; `PUBLIC HERMES_ENABLE_DIRECT_BCGEN` when enabled) and `hermesSema` (`ASTLowering.cpp`, `ESTreeClone.cpp`, `FlowChecker*.cpp`, `FlowContext.cpp`, `FlowRelation.cpp`, `FlowTypeHash.cpp`, `FlowTypesDumper.cpp`, `SemResolve.cpp`; `LINK_OBJLIBS hermesSemaUntyped`; `PUBLIC HERMES_ENABLE_DIRECT_BCGEN` when enabled).
   - `lib/CMakeLists.txt`: add `hermesSemaUntyped_obj` alongside `hermesSema_obj` in both `hermescompiler` (`:126`) and `hermesvm_a` (`:171`).
6. **Pre-existing debugger safety guard:**
   - `include/hermes/BCGen/HBC/DebugInfo.h:318-323`: add `bool hasScopingInfoAt(uint32_t envIdx) const { return envIdx != 0 && envIdx <= scopingInfoTable_.size(); }`.
   - `lib/VM/Debugger/Debugger.cpp:1138-1140`: guard `debugInfo->getScopingInfoAt(srcLocOpt->envIdx)` with `if (!debugInfo->hasScopingInfoAt(srcLocOpt->envIdx)) { return llvh::None; }`.

### Task 1 Verification
- Configure and build ASan+Debug+Debugger+JIT (`/tmp/sh-s2-asan`, `-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=ON -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2 -DHERMES_ENABLE_NAPI=ON -DHERMES_ENABLE_ADDRESS_SANITIZER=ON -DCMAKE_CXX_FLAGS="-O1" -DCMAKE_C_FLAGS="-O1"`) building **all unit tests and tools**: `HermesUnitTests` (i.e. `HermesASTTests`, `HermesIRTests`, `HermesOptimizerTests`, `HermesBCGenTests`, `APITests`, `APILeanTests`, `HermesVMRuntimeTests`, `NapiTests`), plus `hermes`, `hermesc`, `shermes`, `hbcdump`, `hbc-attribute`, `hbc-diff`, `hbc-deltaprep`, `emhermesc`, `hdb`, `hvm`, `napi-runner`.
- Run `HermesASTTests`, `DirectInfraTest.*` (assert `>= 21` tests run), and `DirectDebuggerTest.*` (assert `>= 30` tests run).
- Run standalone header syntax checks (`clang++ -fsyntax-only -std=c++17 ...`) on all 10 modified headers (`FunctionInfo.h`, `Operations.h`, `BytecodeFileFormat.h`, `BCProvider.h`, `DebugInfo.h`, `Bytecode.h`, `HBC.h`, `BCProviderFromSrc.h`, `SemResolve.h`, `SerializedLiteralGenerator.h`).
- Commit Task 1 cleanly.

---

## Task 2: Link-Time HBC IR Hook Boundary (`HBCIRHooks.h`, `HBCIR.cpp`, `HBCDirectOnly.cpp`) + Routing & N-API Contract

**Goal:** Factor every remaining IR/IRGen/Optimizer/BytecodeGenerator reference out of `Bytecode.cpp`, `BCProviderFromSrc.cpp`, and `HBC.cpp` into `HBCIR.cpp` behind `lib/BCGen/HBC/HBCIRHooks.h`, add `HBCDirectOnly.cpp` (immediately excluding it from Buck's `:HermesCompiler` glob so Buck stays green at every commit!), expose `hbc::hasIRCompiler()` and `CompileFlags::requireIR`, and update N-API and header docs.

### Files to create / edit
1. **`include/hermes/BCGen/HBC/HBC.h`:**
   - Add `bool requireIR{false};` to `CompileFlags` (right after `bool directBCGen{false};`).
   - Declare `bool hasIRCompiler();` with doc comment.
2. **`lib/BCGen/HBC/HBCIRHooks.h` (new internal header):**
   - Self-contained includes: `"hermes/Support/Buffer.h"`, `"hermes/Support/SourceErrorManager.h"`, `"hermes/Utils/Options.h"`, `"llvh/ADT/StringRef.h"`, `<functional>`, `<memory>`, `<string>`, `<utility>`.
   - Exact class keys (`class FunctionInfo;`, never `struct`) declaring `namespace hermes::hbc::detail`:
     - `destroyFunctionIR(Function *)`, `isFunctionIRLazy(const Function *)`, `resetModuleForMoreCompilation(Module *)`
     - `shareModuleContext(const Module *)`, `isModuleLazyCompilation(const Module *)`, `getModuleContext(Module *)`
     - `createBCProviderFromSrcIR(std::shared_ptr<Context>, std::shared_ptr<sema::SemContext>, ESTree::ProgramNode *, SMRange parsedSourceRange, llvh::StringRef topLevelFunctionName, const BytecodeGenerationOptions &, const std::function<void(Module &)> &, const std::function<std::string()> &)`
     - `compileLazyFunctionIR(BCProviderFromSrc *, uint32_t funcID, bool &success, std::string &error)`
     - `compileEvalIR(std::unique_ptr<Buffer>, BCProviderFromSrc *, Function *enclosingIRFunc, const CompileFlags &, uint32_t lexicalScopeIdxInParentFunction, bool &success, std::unique_ptr<BCProviderFromSrc> &result, std::string &error)`
     - `getFunctionIRSourceRange(Function *)`, `getFunctionIRSemInfo(Function *)`, `getVariableInfoAtDepthIR(sema::Decl *, sema::LexicalScope *, sema::LexicalScope *)`.
3. **`lib/BCGen/HBC/Bytecode.cpp`:**
   - Remove `#include "hermes/IR/IR.h"`, include `"HBCIRHooks.h"`.
   - `BytecodeModule::~BytecodeModule()`: clear `functions_` first, then if `bcProviderFromSrc_ && bcProviderFromSrc_->getModule()`, call `detail::resetModuleForMoreCompilation(bcProviderFromSrc_->getModule())`.
   - `BytecodeFunction::~BytecodeFunction()`: if `functionIR_`, call `detail::destroyFunctionIR(functionIR_)`.
   - `BytecodeFunction::isLazy()`: `(functionIR_ && detail::isFunctionIRLazy(functionIR_)) || ...`.
   - Move `ScopedTemplateObjectIDCounter` ctor/dtor to `lib/BCGen/HBC/HBCIR.cpp`.
4. **`lib/BCGen/HBC/BCProviderFromSrc.cpp`:**
   - Remove `#include "hermes/IR/IR.h"` and `#include "hermes/IRGen/IRGen.h"`, include `"HBCIRHooks.h"`.
   - Update out-of-line `CompilationData::CompilationData(...)` to call `detail::shareModuleContext(M.get())` when `M != nullptr` (under `#ifdef HERMES_ENABLE_DIRECT_BCGEN`), and `allowPersistent()` to call `detail::isModuleLazyCompilation(compilationData_.M.get())` when `compilationData_.M != nullptr`.
   - Add early `!hasIRCompiler()` rejection in `BCProviderFromSrc::create(...)` before `Context` allocation / `libhermes` / parsing:
     - `runOptimizationPasses` checked **first** -> `"IR optimization pipeline is not available in Direct-only build"` (takes precedence when both `runOptimizationPasses` and `requireIR` are set).
     - Else if `compileFlags.requireIR` -> `"IR compiler is not available in Direct-only build"`.
     - If `diagHandler != nullptr`: construct temporary `SourceErrorManager sm;`, call `sm.setDiagHandler(diagHandler, diagContext);`, call `sm.error(SMLoc{}, msg);`, and return `{nullptr, "error"}`; else return `{nullptr, msg}`.
   - Update `#ifdef HERMES_ENABLE_DIRECT_BCGEN` routing predicate to:
     `const bool tryDirect = !runOptimizationPasses && !compileFlags.requireIR && (compileFlags.directBCGen || !hasIRCompiler());`
   - Delegate the IR path (`:280-310`) to `detail::createBCProviderFromSrcIR(context, semCtx, program, parsed.getValue()->getSourceRange(), topLevelFunctionName, opts, runOptimizationPasses, getErrorString)` (keeping `context`, `outputManager`, and `getErrorString` alive across the call!).
5. **`lib/BCGen/HBC/HBC.cpp` (exact cut boundaries):**
   - Remove `#include "BytecodeGenerator.h"`, `#include "hermes/IRGen/IRGen.h"`, `#include "hermes/Optimizer/PassManager/Pipeline.h"`; include `"HBCIRHooks.h"`.
   - Apply the exact line-level cuts:

| `HBC.cpp` lines | Treatment |
|---|---|
| `33-35, 59-106` | Move `fullOptimizationPipeline`, `generateBytecodeModule`, `generateBytecodeFunctionLazy`, `generateBytecodeModuleForEval` to `HBCIR.cpp`. |
| `37-57` | Keep `createBCProviderFromSrc` wrapper shared in `HBC.cpp`. |
| `108-215` | Keep `LazyCompilationThreadData`, `compileLazyFunctionWorker` Direct path, and `#ifdef HERMES_ENABLE_DIRECT_BCGEN` `assert(!bcModule->isDirectMode())` shared in `HBC.cpp` (bind `bcModule`/`lazyFunc` inside `#ifdef HERMES_ENABLE_DIRECT_BCGEN` so `DIRECT_BCGEN=OFF` has zero unused-variable warnings!). |
| `217-310` | Move to `detail::compileLazyFunctionIR` in `HBCIR.cpp` (reacquiring `bcModule`/`lazyFunc` from `provider` and `funcID`; keep `#define DEBUG_TYPE "hbc-backend"` in `HBCIR.cpp` for `LLVM_DEBUG` at `:231-235`). |
| `313-482` | Keep `EvalThreadData`, `compileEvalWorker` Direct path, and the null-`Function *F` check (`:475-482`, returning `"Unable to find scope data for local eval (generators are unsupported)"`) shared in `HBC.cpp`. |
| `484-605` | Move to `detail::compileEvalIR` in `HBCIR.cpp` (passing `enclosingIRFunc = F` and adapting `data->` fields to parameters). |
| `610-633` | Keep `compileLazyFunction` (including lazy error caching) shared in `HBC.cpp`. |
| `635-840` | Keep `findSMLocFromCoords`, `findSMRangeForLine`, `findSourceText`, `coordsInLazyFunction` shared in `HBC.cpp`; replace `provider->getModule()->getContext()` with `detail::getModuleContext(provider->getModule())` (adapting reference expressions to `Context *`, e.g., `ctx = detail::getModuleContext(...)` at `:646` and pointer-member `->getSourceErrorManager()` at `:682`) and `F->getSourceRange()` with `detail::getFunctionIRSourceRange(F)` in **both** `#ifdef HERMES_ENABLE_DIRECT_BCGEN` and `#else` branches. |
| `842-934` | Keep `compileEvalModule`, `shouldListDecl`, `getFunctionInfo`, and `getVariableCounts` shared in `HBC.cpp`; replace `F->getEvalCompilationDataInst()` (`:909-913`) with `detail::getFunctionIRSemInfo(F)` (keeping the null check at `:905-908` shared). |
| `935-1072` | Keep `getVariableInfoAtDepth` (including `CachedValues` lookup and update at `:1067-1069` and `decl->name.str()`) shared in `HBC.cpp`; replace lines `:1052-1065` + slot lookup at `:1071` with `auto [varScopeDepth, slotInEnv] = detail::getVariableInfoAtDepthIR(decl, beginLexScope, lexScope);`. |

6. **`lib/BCGen/HBC/HBCIR.cpp` (new — Full backend):**
   - Defines `#define DEBUG_TYPE "hbc-backend"`, `hbc::hasIRCompiler() { return true; }`, `fullOptimizationPipeline`, `generateBytecodeModule`, `generateBytecodeFunctionLazy`, `generateBytecodeModuleForEval`, `ScopedTemplateObjectIDCounter`, and all `detail::*` hooks (qualifying `BCProviderFromSrc::CompilationData` and `BCProviderFromSrc::createFromBytecodeModule`, preserving `~BytecodeFunction` `replaceAllUsesWith(nullptr)` -> `eraseFrom*NoDestroy()` -> `Value::destroy(F)`).
7. **`lib/BCGen/HBC/HBCDirectOnly.cpp` (new — Direct-only backend, guarded `#ifdef HERMES_ENABLE_DIRECT_BCGEN`):**
   - Defines `hbc::hasIRCompiler() { return false; }`, `fullOptimizationPipeline` (`hermes_fatal(...)`, referenced by `CompileJS.cpp`), and all `detail::*` hooks (asserting `!F`/`!M` and returning safe no-op/error values). Deliberately omits `generateBytecodeModule`, `generateBytecodeFunctionLazy`, and `generateBytecodeModuleForEval` so accidental calls fail at link time. Zero IR/IRGen/Optimizer/`BytecodeGenerator.h` includes.
8. **`lib/BCGen/HBC/HBCStub.cpp` (Lean backend):**
   - Add `bool hasIRCompiler() { return false; }`.
9. **`lib/BCGen/HBC/CMakeLists.txt` & `xplat/static_h/BUCK`:**
   - Add `HBCIR.cpp` to `hermesHBCBackend` in `lib/BCGen/HBC/CMakeLists.txt`.
   - Exclude `"lib/BCGen/HBC/HBCDirectOnly.cpp"` from `:HermesCompiler` (`BUCK:652-655`) right in Task 2 so Buck stays clean at every commit!
10. **`API/napi/hermes_napi.cpp:716-718` & doc comments:**
    - In `case hermes_compiler_ir:`: set `compileFlags.directBCGen = false; compileFlags.requireIR = true;`.
    - Update comments in `public/hermes/Public/RuntimeConfig.h:174-176`, `API/napi/hermes_napi.h:192-201`, and `API/hermes/CompileJS.h:26-29` (documenting `0:0` for locationless backend diagnostics).

### Task 2 Verification
- Build & test `/tmp/sh-s2-asan` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=ON -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_ENABLE_NAPI=ON`): `DirectInfraTest.*` (`>= 21` run), `DirectDebuggerTest.*` (`>= 30` run), `NapiTests`, `APILeanTests`, Direct+JIT lit.
- Configure, build & test `/tmp/sh-s2-off` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=OFF -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_ENABLE_NAPI=ON`): `HermesBCGenTests` (`>= 41` run), `APITests` (`--gtest_filter="DebuggerAPITest.*:DebuggerTest.*"`), `APILeanTests`, `NapiTests`, `hermes`, `hermesc`, `shermes`.
- Verify standalone syntax compile of `HBCIRHooks.h`, `HBC.h`, `BCProviderFromSrc.h`, `Bytecode.h` under both `ON` and `OFF`.
- Verify Buck Full builds cleanly at the Task 2 boundary: `buck2 build fbsource//xplat/static_h:HermesCompiler fbsource//xplat/static_h:hermes`.
- Commit Task 2 cleanly.

---

## Task 3: CMake & Buck Direct-Only Runtime Targets (`hermesvmdirect` / `HermesCompilerDirect`)

**Goal:** Wire the Direct-only runtime VM library, JSI runners, `compileJSDirect`, and `APIDirectTests` into CMake and Buck (including `xplat/hermes_common/`), and establish the non-ASan strict-link build directory needed by Task 4.

### Files to edit
1. **`lib/BCGen/HBC/CMakeLists.txt`:**
   - Factor `hbc_core_sources` (`HBC.cpp`, `Bytecode.cpp`, `BytecodeStream.cpp`, `BCProvider.cpp`, `BCProviderFromSrc.cpp`, `ConsecutiveStringStorage.cpp`, `DebugInfo.cpp`, `DebugInfoNonLean.cpp`, `SimpleBytecodeBuilder.cpp`, `StringKind.cpp`, `UniquingFilenameTable.cpp`, `UniquingStringLiteralTable.cpp`).
   - `hermesHBCBackend`: `${hbc_core_sources}`, `HBCIR.cpp`, `ISel.cpp`, `BytecodeGenerator.cpp`, `BytecodeDisassembler.cpp`, `BytecodeFormConverter.cpp`, `Passes.cpp`, `LoweringPipelines.cpp`, `Passes/*.cpp`, `${direct_bcgen_sources}`.
   - Under `if(HERMES_ENABLE_DIRECT_BCGEN)`: define `hermesHBCBackendDirect` using `${hbc_core_sources}`, `HBCDirectOnly.cpp`, `${direct_bcgen_sources}`, `LINK_OBJLIBS hermesSemaUntyped hermesParser hermesAST hermesFrontEndDefs hermesInst hermesRegex hermesSourceMap hermesSupport`, `target_compile_definitions(hermesHBCBackendDirect_obj PUBLIC HERMES_ENABLE_DIRECT_BCGEN)`.
2. **`lib/CMakeLists.txt`:**
   - Under `if(HERMES_ENABLE_DIRECT_BCGEN)`:
     - Define `hermesvmdirect_a` (STATIC) with `target_include_directories(hermesvmdirect_a PUBLIC ${HERMESVM_PUBLIC_INCLUDE_DIRS})` and `target_compile_definitions(hermesvmdirect_a PUBLIC HERMES_ENABLE_DIRECT_BCGEN)`, linking: `LLVHSupport_obj`, `${BOOST_CONTEXT_LIB}`, `dtoa_obj`, `hermesapi_obj`, `hermesADT_obj`, `hermesAST_obj`, `hermesFrontEndDefs_obj`, `hermesHBCBackendDirect_obj`, `hermesInst_obj`, `hermesInstrumentation_obj`, `hermesInternalJavaScript_obj`, `hermesParser_obj`, `hermesPlatformUnicode_obj`, `hermesPlatform_obj`, `hermesPublic_obj`, `hermesRegex_obj`, `hermesSemaUntyped_obj`, `hermesSourceMap_obj`, `hermesSupport_obj`, `hermesVMRuntime_obj`, `zip_obj`.
     - Inside the existing `if(HERMES_ENABLE_INTL)` block (`lib/CMakeLists.txt:314-318`, **after** `INTL_OBJ_LIBS` is defined!): add `if(HERMES_ENABLE_DIRECT_BCGEN) target_link_libraries(hermesvmdirect_a PUBLIC ${INTL_OBJ_LIBS}) endif()`.
     - Define `hermesvmdirect` (SHARED `dummy.cpp`) mirroring `hermesvmlean`/`hermesvm` across Apple (`-force_load`), MSVC (`/WHOLEARCHIVE`), Linux (`-Wl,--whole-archive`), `HERMES_ENABLE_NAPI`, `HERMES_BUILD_SHARED_JSI` (`target_link_libraries(hermesvmdirect PUBLIC jsi)`), `HERMES_EXTRA_LINKER_FLAGS`, `target_include_directories(hermesvmdirect PUBLIC ${HERMESVM_PUBLIC_INCLUDE_DIRS})`, and `target_compile_definitions(hermesvmdirect PUBLIC HERMES_ENABLE_DIRECT_BCGEN)`.
3. **`API/hermes/CMakeLists.txt`:**
   - Under `if(HERMES_ENABLE_DIRECT_BCGEN)`: add `compileJSDirect` (`CompileJS.cpp`, `LINK_OBJLIBS hermesPublic hermesHBCBackendDirect`).
4. **`tools/jsi/CMakeLists.txt` & root `CMakeLists.txt:783-786`:**
   - Under `if(HERMES_ENABLE_DIRECT_BCGEN)` in `tools/jsi/CMakeLists.txt`: add `hermes-jsi-direct` (`LINK_OBJLIBS hermesvmdirect_a timerStats`) and `hermes-jsi-direct-shared` (`target_link_libraries(... PRIVATE hermesvmdirect timerStats)`).
   - Under `if(HERMES_ENABLE_DIRECT_BCGEN)` in root `CMakeLists.txt` (right next to `HERMES_TEST_DEPS` at `:783-786`): append `hermes-jsi-direct`, `hermes-jsi-direct-shared`, and `compileJSDirect` to `HERMES_TEST_DEPS` so `check-hermes` always builds and links both static and shared Direct targets.
5. **`unittests/API/CMakeLists.txt`:**
   - Place **after** the EH/RTTI block (`:47-54`, alongside `APILeanTests`), under `if(HERMES_ENABLE_DIRECT_BCGEN)`:
     - `add_hermes_unittest(APIDirectTests APIDirectTest.cpp)`
     - Link in GNU-ld-safe dependency order (dependents before `hermesvmdirect_a`!):
       - When `HERMES_ENABLE_NAPI`: `target_link_libraries(APIDirectTests hermesNapi hermesNapiCompile compileJSDirect hermesvmdirect_a)`, `target_include_directories(APIDirectTests PRIVATE ${PROJECT_SOURCE_DIR}/API/napi)`, `target_compile_definitions(APIDirectTests PRIVATE HERMES_TEST_DIRECT_NAPI=1 NAPI_VERSION=10)`.
       - When `NOT HERMES_ENABLE_NAPI`: `target_link_libraries(APIDirectTests compileJSDirect hermesvmdirect_a)`.
6. **`xplat/hermes_common/BUCK` & `xplat/hermes_common/defs.bzl`:**
   - Add `fb_native.constraint(name = "sh_direct_only_vm", default = "disabled", values = ["enabled", "disabled"], visibility = ["PUBLIC"])` in `xplat/hermes_common/BUCK`.
   - Update **both** trunk arms of `//xplat/hermes_common:HermesCompiler` (`xplat/hermes_common/BUCK:349,356`) using **fully-qualified string target labels**:
     ```python
     select({
         "//xplat/hermes_common:lean_vm[enabled]": "//xplat/static_h:HermesCompilerLean",
         "DEFAULT": select({
             "//xplat/hermes_common:sh_direct_only_vm[enabled]": "//xplat/static_h:HermesCompilerDirect",
             "DEFAULT": "//xplat/static_h:HermesCompiler",
         }),
     })
     ```
   - Add `sh_direct_only_vm_enabled()` in `xplat/hermes_common/defs.bzl` (`lean_vm[enabled]` -> `False`, else `sh_direct_only_vm[enabled]` -> `True`, `disabled` -> `False`), and update `sh_direct_bcgen_mobile_enabled()` to `selects.or_(sh_direct_only_vm_enabled(), _is_sh_mobile_feature_enabled("fbsource//xplat/hermes_common:sh_direct_bcgen"))`.
7. **`xplat/static_h/BUCK`:**
   - Refactor the `HermesCompiler` loop (`BUCK:614-723`) to `for variant in ["lean", "direct", "full"]`, generating `:HermesCompilerLean`, `:HermesCompilerDirect`, and `:HermesCompiler`:
     - **Explicitly replace the initial common source glob (`BUCK:617-635`) for `"direct"`** so `:HermesCompilerDirect` compiles ONLY:
       - `lib/AST/**/*.cpp`, `lib/ADT/**/*.cpp`, `lib/Parser/**/*.cpp`, `lib/Inst/**/*.cpp`, `lib/Support/**/*.cpp`, `lib/SourceMap/**/*.cpp`, `lib/FrontEndDefs/**/*.cpp`, `lib/Regex/**/*.cpp`, `lib/Platform/Unicode/CharacterProperties.cpp`
       - `lib/Sema/{ASTEval,CheckImplicitReturn,DeclCollector,ScopedFunctionPromoter,SemContext,SemResolveUntyped,SemanticResolver}.cpp`
       - `lib/BCGen/HBC/{BCProvider,BCProviderFromSrc,Bytecode,BytecodeStream,ConsecutiveStringStorage,DebugInfo,DebugInfoNonLean,HBC,HBCDirectOnly,SimpleBytecodeBuilder,StringKind,UniquingFilenameTable,UniquingStringLiteralTable}.cpp`
       - `lib/BCGen/HBC/DirectBCGen/**/*.cpp`
     - `"direct"` omits `:TypedLibInc` / `:TypedLanguageInc`, keeps `fast_float` + `dragonbox` headers, `exported_headers`, Boost flags/deps, `preferred_linkage = "static"`, `hermes_compiler_oz_flags`, and sets `exported_preprocessor_flags = ["-DHERMES_ENABLE_DIRECT_BCGEN"]`.
     - `"full"` and `"lean"` remain unchanged (with `"full"` already excluding `HBCDirectOnly.cpp`).
   - Update `:HermesAPI` `deps` (`BUCK:1231-1234`) with list-valued local labels:
     ```python
     select({
         "//xplat/hermes_common:lean_vm[enabled]": [":HermesCompilerLean"],
         "DEFAULT": select({
             "//xplat/hermes_common:sh_direct_only_vm[enabled]": [":HermesCompilerDirect"],
             "DEFAULT": [":HermesCompiler"],
         }),
     })
     ```
   - Exclude `"unittests/API/APIDirectTest.cpp"` from `:HermesUnitTests` (`BUCK:1769`).
   - Add `:APIDirectTests` (`fb_xplat_cxx_test`): `srcs = [("unittests/API/APIDirectTest.cpp", ["-frtti", "-fexceptions"])]` (with Windows/MSVC flag handling mirrored from `BUCK:1757-1784`), `header_namespace = ""`, `compiler_flags = hermes_common_compiler_flags`, `preprocessor_flags = ["-DUNIT_TEST"]`, `modifiers = ["fbsource//xplat/hermes_common:sh_direct_only_vm[enabled]"]`, `platforms = (APPLE, CXX, FBCODE, WINDOWS)`, `deps = [":HermesAPI"]`.
8. **`AGENTS.md:140`:** Update "two VM variants" to mention all three variants (`hermesvm`, `hermesvmdirect`, `hermesvmlean`).
9. Create initial minimal `unittests/API/APIDirectTest.cpp` (expanded in Task 4).

### Task 3 Verification
- Build in `/tmp/sh-s2-asan`: `hermesvmdirect_a`, `hermesvmdirect`, `hermes-jsi-direct`, `hermes-jsi-direct-shared`, `APIDirectTests`.
- Smoke-test both JSI runners: `./bin/hermes-jsi-direct --eval 'eval("40+2")' --print` == `42` and `./bin/hermes-jsi-direct-shared --eval 'eval("40+2")' --print` == `42` (exercising both preparation and evaluation at `tools/jsi/jsi.cpp:101-115`).
- Configure and build non-ASan strict-link build `/tmp/sh-s2-jit-nodbg` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=ON -DHERMES_ENABLE_DEBUGGER=OFF -DHERMESVM_ALLOW_JIT=2 -DHERMES_ENABLE_NAPI=OFF -DHERMES_EXTRA_LINKER_FLAGS="-Wl,-z,defs"`) targeting `hermesvmdirect`, `hermes-jsi-direct-shared`, `APIDirectTests`.
- Build & run Buck `:APIDirectTests` (`buck2 test fbsource//xplat/static_h:APIDirectTests`).
- Commit Task 3 cleanly.

---

## Task 4: Comprehensive Tests (`APIDirectTest.cpp`, `APILeanTest.cpp`, `DirectInfraTest.cpp`, `HBC.cpp`) & Mechanical Exclusion Proofs

**Goal:** Implement the complete test suite (with an explicit "fails when / mutation check" per test following `DESIGN-PRINCIPLES.md` #6) and execute every mechanical exclusion, ABI, and Buck-graph proof.

### Tests to write (with explicit failure contracts)
1. **`unittests/API/APIDirectTest.cpp`** (explicitly including `"hermes/BCGen/HBC/BCProviderFromSrc.h"`, `"hermes/BCGen/HBC/HBC.h"`, `"hermes/VM/CodeBlock.h"`, `"hermes/VM/Runtime.h"`, `"hermes/VM/JIT/Config.h"`, `"hermes/CompileJS.h"`, `"hermes/hermes.h"`, plus `#ifdef HERMES_ENABLE_DEBUGGER` `"hermes/DebuggerAPI.h"` and `#ifdef HERMES_TEST_DIRECT_NAPI` `"hermes_napi.h"`, `"hermes_napi_compile.h"`):
   - **`HasIRCompilerFalse`:** `EXPECT_FALSE(hermes::hbc::hasIRCompiler())`. *(Fails if linked against `HBCIR.cpp`.)*
   - **`DefaultRuntimeDirectEvalAndVmRun`:** Exercise BOTH `DirectEval=true` and `DirectEval=false` with default `DirectBCGen=false`: closures, classes/private fields, generators, `async`/`await` (explicitly draining microtasks via `rt->drainMicrotasks()` and asserting resolved result), `eval()`, `new Function()`, `$SHBuiltin.call`, deep `+`/`=` chains; ALSO exercise `hermes::vm::Runtime::run()` directly (`lib/VM/Runtime.cpp:1116-1136`). *(Fails if `DirectEval=false` or default `DirectBCGen=false` rejects compilation or skips DirectBCGen.)*
   - **`LazyCompilationDeferredErrorsAndCaching`:** Construct a `>= 65,536`-byte script with two lazy functions whose **bodies** each exceed `160` bytes (`JSParserImpl.cpp:740-756`): `badSema` containing duplicate `let x = 1; let x = 2;`, and `badDirect` containing `import("x")`, plus a valid sibling function `okFn`. Verify via `BCProviderFromSrc` + JS execution: (a) both `badSema` and `badDirect` satisfy `bcFunc.isLazy()` and `!bcFunc.getLazyCompileError()` BEFORE invocation; (b) `okFn` runs cleanly; (c) first JS invocation of `badSema()` throws duplicate-declaration `SyntaxError`, and first JS invocation of `badDirect()` throws `"Invalid expression"` `SyntaxError` (exercising `CodeBlock.cpp:264-278`); (d) both stubs remain lazy with cached error, and calling `compileLazyFunction` twice returns the **exact same cached `StringRef::data()` pointer** (proving cache hit at `HBC.cpp:615-619`, not recompile); (e) `okFn` still executes cleanly after both failures.
   - **`PreparedJavaScriptEagerAndDeferred`:** Use paired **`65,535`-byte** (eager -> `BCProviderFromBuffer`) and **`65,536`-byte** (deferred -> `BCProviderFromSrc`) scripts exercising the exact boundary at `API/hermes/hermes.cpp:2224-2285,2304-2328`. Under `#ifdef HERMES_ENABLE_DEBUGGER`: pause at a breakpoint inside a **non-global function after local initialization** in the 65,535-byte script, assert via internal `RuntimeModule`/`Bytecode`/`DebugInfo` inspection that the provider is buffer-backed (`!llvh::isa<BCProviderFromSrc>`), the stopped location has `envIdx > 0`, and `!debugInfo->hasScopingInfoAt(envIdx)`, then call `ProgramState::getLexicalInfo(0)` and assert 1 empty scope (`getScopesCount() == 1`, `getVariablesCountInScope(0) == 0`) with zero invalid-access crash *(mutation check: temporarily disabling `hasScopingInfoAt` in `Debugger.cpp` triggers a detectable ASan fault/SEGV in `getScopingInfoAt`!)*. In the 65,536-byte deferred script, verify breakpoint + variable inspection + `evalInFrame` succeed.
   - **`CompileJSDirectAndEarlyRejectionPrecedence`:**
     - `hermes::compileJS(optimize=false)` produces runnable HBC.
     - `hermes::compileJS(optimize=true)` on **malformed JS** (`"function ("`) returns `false` both without and with `DiagnosticHandler` (proving rejection occurs BEFORE parsing, never emitting a parse error, with 1 callback, `DiagnosticHandler::Error`, `"IR optimization pipeline is not available"`, `line == 0`, `column == 0`).
     - Direct `hbc::createBCProviderFromSrc()` tests on malformed JS:
       1. `runOptimizationPasses != nullptr` + `requireIR = true` (asserting optimizer callback is **never invoked**, optimization rejection takes precedence over `requireIR`, returned string is `"error"` with raw `diagHandler` and exact full message without `diagHandler`, and raw `SMDiagnostic` has `DK_Error` + message).
       2. `runOptimizationPasses == nullptr` + `requireIR = true` (both with and without raw `diagHandler`, asserting `"IR compiler is not available"`).
   - **`NonDebugLocalEvalReturnsScopeDataError` (OUTSIDE `#ifdef HERMES_ENABLE_DEBUGGER`!):** Compile a non-debug (`CompileFlags::debug = false`) Direct source-backed `BCProviderFromSrc`, verify `enclosingFunc.getDirectMeta() == nullptr && enclosingFunc.getFunctionIR() == nullptr`, call `hbc::compileEvalModule(...)`, and assert error contains `"Unable to find scope data"` (never `"IR compiler is not available"` and never `"Code compiled without support for eval"`). *(Fails if the null-`F` check is moved out of shared `HBC.cpp`.)*
   - **`#ifdef HERMES_ENABLE_DEBUGGER` (`DebuggerSteppingVariablesEvalAndLazyBreakpoint`):** Breakpoints, stepping, variable inspection (`getVariableCounts` / `getVariableInfoAtDepth`), `evalInFrame()`, and lazy function breakpoint resolution — all on `hermesvmdirect_a` / `:HermesCompilerDirect`.
   - **`#ifdef HERMES_TEST_DIRECT_NAPI` (`NapiRunScriptAndCompileToBytecode`):** Initialize `struct_size` on every flags struct (`hermes_run_script_flags`, `hermes_compile_flags`), check and clear pending exceptions between calls:
     - `hermes_run_script` with `hermes_compiler_default` (both `DirectEval=true` and `false`) and `hermes_compiler_direct` succeed.
     - `hermes_run_script` with `hermes_compiler_ir` and a **NUL-inclusive buffer** (`size = len + 1` where `buf[len] == '\0'`, exercising `WeirdZeroTerminatedBuffer` ownership transfer at `hermes_napi.cpp:679-685`): raises `SyntaxError` containing `"IR compiler is not available"` AND invokes the finalize callback **exactly once** with the original `(data, size, hint)`.
     - Control: invalid `flags.compiler_mode = 99u` (field type is `uint32_t` at `API/napi/hermes_napi.h:221-224`, avoiding UB enum conversion) returns `napi_invalid_arg` with finalize callback invoked **zero** times (before ownership transfer).
     - `hermes_compile_to_bytecode`: `optimize=false` (both `direct_bcgen=false` and `true`) succeeds and produces runnable HBC; `optimize=true, direct_bcgen=true` returns `napi_invalid_arg`; `optimize=true, direct_bcgen=false` raises `SyntaxError` containing `"IR optimization pipeline is not available"`.
   - **`#if !defined(HERMES_ENABLE_DEBUGGER) && HERMESVM_JIT` (`DirectOnlyJITExecution`):** Create `hermes::vm::Runtime` with `RuntimeConfig::Builder().withEnableJIT(true).withForceJIT(true).withAsyncBreakCheckInEval(false)`, run a JS function returning a closure, keep the `JSFunction` rooted in a `PinnedValue<JSFunction>` (`Locals` + `LocalsRAII`), invoke it once, assert `cb->getJITCompiled() != nullptr` **before** the second invocation, then invoke it a second time through the JIT'd entry and verify the computed return value. *(Fails if JIT is disabled or rejects Direct bytecode.)*
2. **`unittests/API/APILeanTest.cpp`:** Include `"hermes/BCGen/HBC/HBC.h"` and add `EXPECT_FALSE(hermes::hbc::hasIRCompiler())`.
3. **`unittests/BCGen/DirectInfraTest.cpp` & `unittests/BCGen/HBC.cpp`:**
   - In `unittests/BCGen/HBC.cpp` (compiled in **both** `DIRECT_BCGEN=ON` and `OFF` builds!): add `EXPECT_TRUE(hermes::hbc::hasIRCompiler())`.
   - In `unittests/BCGen/DirectInfraTest.cpp`: add Full-routing test guarding every `resetIRGenEntryCountForTest()` and `getIRGenEntryCountForTest()` call with `#ifndef NDEBUG` (retaining `getModule()` and `isDirectMode()` assertions in all configurations):
     1. `#ifndef NDEBUG` `resetIRGenEntryCountForTest();` `#endif` -> `BCProviderFromSrc::create(...)` with `flags.debug = true, flags.requireIR = true, flags.directBCGen = true` -> `EXPECT_NE(prov->getModule(), nullptr)`, `EXPECT_FALSE(prov->getBytecodeModule()->isDirectMode())`, `#ifndef NDEBUG` `EXPECT_GT(getIRGenEntryCountForTest(), 0u);` `#endif`.
     2. `#ifndef NDEBUG` `resetIRGenEntryCountForTest();` `#endif` -> default eager (`flags.debug = false, flags.requireIR = true, flags.directBCGen = true`) -> `EXPECT_FALSE(prov->getBytecodeModule()->isDirectMode())`, `#ifndef NDEBUG` `EXPECT_GT(getIRGenEntryCountForTest(), 0u);` `#endif`.
     3. `#ifndef NDEBUG` `resetIRGenEntryCountForTest();` `#endif` -> complementary control (`flags.debug = true, flags.requireIR = false, flags.directBCGen = true`) -> `EXPECT_EQ(prov->getModule(), nullptr)`, `EXPECT_TRUE(prov->getBytecodeModule()->isDirectMode())`, `#ifndef NDEBUG` `EXPECT_EQ(getIRGenEntryCountForTest(), 0u);` `#endif`.

### Mechanical exclusion & ABI proofs (executed & asserted zero exit code)
1. **Standalone header compile check** (`ON` and `OFF`) on all 11 headers (`HBC.h`, `BCProviderFromSrc.h`, `Bytecode.h`, `BytecodeFileFormat.h`, `BCProvider.h`, `DebugInfo.h`, `FunctionInfo.h`, `Operations.h`, `SemResolve.h`, `SerializedLiteralGenerator.h`, `HBCIRHooks.h`).
2. **`ninja -t deps` transitive header check** on the complete object inventory of `hermesHBCBackendDirect_obj`, `hermesSemaUntyped_obj`, `hermesAST_obj`, `hermesParser_obj`, and `hermesVMRuntime_obj` (asserting non-empty dep records for every object, zero stale/missing records, and zero deps on `hermes/IR/`, `hermes/IRGen/`, `hermes/Optimizer/`, `hermes/Utils/Dumper.h`, `hermes/Sema/FlowContext.h`, `FlowChecker.h`, `hermes/BCGen/Exceptions.h`, `BytecodeGenerator.h`).
3. **Full-path Ninja build-edge check + `ar t libhermesvmdirect_a.a` allowlist with multiplicities:** inspect full object paths fed into `libhermesvmdirect_a.a` (keeping legitimate `lib/Parser/FlowHelpers.cpp.o`, asserting zero objects from `lib/IR/`, `lib/IRGen/`, `lib/Optimizer/`, `lib/BCGen/*.cpp`, `lib/BCGen/SH/`, `lib/TypedLib/`, `lib/AST2JS/`, `lib/Utils/`, `lib/Sema/{Flow*,ASTLowering,ESTreeClone,SemResolve}.cpp`, or `lib/BCGen/HBC/{ISel,BytecodeGenerator,BytecodeDisassembler,BytecodeFormConverter,LoweringPipelines,Passes*,HBCIR}.cpp`) AND verify `ar t` matches the exact expected object allowlist.
4. **Non-ASan `-Wl,-z,defs` link check** (already built in `/tmp/sh-s2-jit-nodbg` in Task 3!) + **`nm -C --defined-only` positive control on `libhermesvm_a.a`** (asserting ALL 16 forbidden symbols are defined in Full) + **negative zero-match `nm -C` check on `libhermesvmdirect_a.a`, `libhermesvmdirect.so`, and `hermes-jsi-direct`** (`ESTreeIRGen`, `generateIRFromESTree`, `hermes::Module::`, `hermes::IRBuilder::`, `runFullOptimizationPasses`, `BytecodeModuleGenerator`, `runHBCISel`, `FlowChecker`, `FlowContext`, `lowerAST`, `RegisterAllocator`, `LiteralBufferBuilder`, `BytecodeDisassembler`, `IRPrinter`, `generateSH`, `hermes::generateJS`).
5. **Shared-library exported runtime + N-API surface check:** compare the complete public dynamic export set (`nm -D --defined-only -g`, comparing original mangled/C symbol names for exact ABI identity and using `c++filt` for namespace classification) of `libhermesvmdirect.so` vs. `libhermesvm.so` (with `-DHERMES_ENABLE_NAPI=ON`), verifying non-empty positive controls and exact parity across every exported public runtime family: `facebook::hermes::*`, bundled `facebook::jsi::*` (when `HERMES_BUILD_SHARED_JSI=OFF`; for `HERMES_BUILD_SHARED_JSI=ON`, verify `libjsi.so` in `DT_NEEDED` instead), Static Hermes C runtime (`_sh_*`, `_SH_*`), `napi_*`, `node_api_*`, `hermes_napi_*`, and `hermes_run_*` (keeping the separate static compile libraries `compileJS`/`hermesNapiCompile` outside the shared-library export check).
6. **Buck target-graph & Android compiler-flag proofs (`buck2 cquery`):**
   - Exclude execution-platform host tools (`attrfilter` / target-dep walk) and verify `:APIDirectTests` and `:HermesAPI` (under `sh_direct_only_vm[enabled]`) depend on `:HermesCompilerDirect` and exclude `:HermesCompiler` / `:HermesCompilerLean`.
   - Verify `sh_direct_only_vm[enabled]` + `lean_vm[enabled]` selects `:HermesCompilerLean` and does NOT inject `-DHERMES_ENABLE_DIRECT_BCGEN` on Android Lean.
   - Verify Android target compilation flags on `:HermesAPI` + `:HermesCompilerDirect` under `sh_direct_only_vm[enabled]` (with `sh_direct_bcgen` left off) BOTH define `-DHERMES_ENABLE_DIRECT_BCGEN`.
   - Verify `//xplat/hermes_common:HermesAPI` and `//xplat/hermes_common:HermesCompiler` both select `//xplat/static_h:HermesCompilerDirect` under `sh_branch[trunk]` + `sh_direct_only_vm[enabled]`, and default to `stable` when `sh_branch` is unset.

### Task 4 Verification
- Run all unit tests (verifying non-zero gtest counts) and all 6 mechanical proofs above; commit Task 4 cleanly.

---

## Task 5: Full Matrix Verification, Release Binary Size & Callgrind Measurements, Dual Code Review, Squash & Publication

1. **CMake matrix (using exact CMake option names):**
   - `/tmp/sh-s2-asan` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=ON -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON -DHERMESVM_ALLOW_JIT=2 -DHERMES_ENABLE_NAPI=ON -DHERMES_ENABLE_ADDRESS_SANITIZER=ON`): `APIDirectTests`, `hermes-jsi-direct` & `hermes-jsi-direct-shared` (`--eval 'eval("40+2")' --print` == `42`), `HermesBCGenTests`, `APITests`, `APILeanTests`, `NapiTests`, `HermesASTTests`, `check-hermes` (`LIT_OPTS="-j16"` — noting known baseline `jit/x86-64/strings.js` debugger+JIT incompatibility from memory).
   - `/tmp/sh-s2-jit-nodbg` (non-ASan Debug, `-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=ON -DHERMES_ENABLE_DEBUGGER=OFF -DHERMESVM_ALLOW_JIT=2 -DHERMES_ENABLE_NAPI=OFF -DHERMES_EXTRA_LINKER_FLAGS="-Wl,-z,defs"`): `APIDirectTests` (including `DirectOnlyJITExecution` proving `getJITCompiled() != nullptr`), `hermes-jsi-direct-shared`, and JIT lit (`test/jit/`).
   - `/tmp/sh-s2-off` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=OFF -DHERMES_ENABLE_DEBUGGER=ON -DHERMES_ENABLE_NAPI=ON`) and `/tmp/sh-s2-off-nodbg` (`-DCMAKE_BUILD_TYPE=Debug -DHERMES_ENABLE_DIRECT_BCGEN=OFF -DHERMES_ENABLE_DEBUGGER=OFF -DHERMES_ENABLE_NAPI=ON`): `HermesBCGenTests` (`HBC.cpp` `hasIRCompiler() == true`), `APITests` (`--gtest_filter="DebuggerAPITest.*:DebuggerTest.*"` / full `APITests`), `APILeanTests`, `NapiTests`, `hermes`, `hermesc`, `shermes`, plus full `check-hermes` (`LIT_OPTS="-j16"`) on `/tmp/sh-s2-off`.
2. **Buck2 matrix:**
   - `buck2 test fbsource//xplat/static_h:APIDirectTests`
   - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:APIDirectTests`
   - `buck2 test fbsource//xplat/static_h:HermesUnitTests`
   - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:HermesUnitTests`
   - `buck2 test fbsource//xplat/static_h:lit`
   - `buck2 test @fbsource//xplat/mode/hermes/linux_arm64 fbsource//xplat/static_h:lit`
   - `buck2 test fbsource//xplat/static_h:testsuite_tests_direct fbsource//xplat/static_h:testsuite_tests_direct_lazy` (Full-backend CLI regression check)
   - Android native shared-library build: `buck2 build --target-platforms ovr_config//platform/android:arm64-fbsource --modifier fbsource//xplat/hermes_common:sh_direct_only_vm[enabled] --modifier fbsource//xplat/hermes_common:intl[enabled] fbsource//xplat/static_h:HermesAPI[shared]` (and use the same `--target-platforms ovr_config//platform/android:arm64-fbsource` for the Android compiler-flag / Lean-precedence `cquery` checks; also verify whether Buck RE serves Apple/Windows builds and report honestly if unserved on this Linux container).
3. **Release `.text` / stripped size & Callgrind (`-O3`, Debugger+MemoryInstrumentation ON, rebuilding `/tmp/sh-s2-base-on` & `/tmp/sh-s2-base-off` + `hermesvmdirect`, `hermes-jsi-direct`):**
   - Compare `.text` and stripped sizes against `/tmp/s2_baseline.txt`: `libhermesvm.so` vs. `libhermesvmdirect.so` vs. `libhermesvmlean.so`; `hermes-jsi` vs. `hermes-jsi-direct` vs. `hermes-jsi-lean`; `hermes` (`ON`/`OFF`) delta vs. baseline (acceptance: zero regression on `DIRECT_BCGEN=OFF` `.text` and Callgrind `Ir`).
   - Run exact Callgrind comparisons on `/tmp/s2_bench_cmp.js` (`hermesc -Od`) and `/tmp/s2_bench_nongen.js` (`hermes -Od`, `hermes -O` OFF, `hermes-jsi` Full, `hermes-jsi-direct` Direct-only).
4. **Lint & Dual whole-branch code review:**
   - Run `arc lint` and resolve all new issues.
   - Spawn BOTH Opus 5.6 and Codex (`gpt-6.3-astra`) whole-branch read-only code reviews over `ccb9525a4ba5..HEAD` until BOTH return `VERDICT: APPROVE`.
5. **Step 7 Squash & Publication:**
   - Squash `ccb9525a4ba5..HEAD` into 1 commit with `sl diff --hidden` empty + byte-for-byte `cmp` tree equality proof on all touched files.
   - Apply `/tightening-commit-messages` and `xplat/static_h/.claude/skills/facebook/reviewing-a-stack-for-publication` (fresh peer reviewer -> `jf submit -r .` stacked on `D141065075` -> post top-level review comment; NEVER land).
