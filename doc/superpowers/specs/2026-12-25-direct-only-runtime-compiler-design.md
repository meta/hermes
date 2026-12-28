# Step 2 Design Spec: Direct-Only Runtime Compiler (`hermesvmdirect` / `HermesCompilerDirect`)

**Date:** 2026-12-25
**Base stack:** `ccb9525a4ba5` (`D141065075`, Step 1: Remove the Direct-to-IR fallback bridge from DirectBCGen)
**Bookmark:** `direct-bcgen-no-ir-runtime`

---

## 1. Goal and Scope

Step 1 (`D141065075`) eliminated all runtime Direct-to-IR fallback paths and removed every direct `#include "hermes/IR/..."`, `#include "hermes/IRGen/..."`, and `#include "../BytecodeGenerator.h"` from `DirectBCGen`. However, building runtime `hermesvm` still compiles and links the IR compiler, optimizer, Static Hermes C backend, TypedLib, AST2JS, and Flow type checker (~2.3 MB of C++ source) into the runtime binary because:

1. Shared runtime headers and translation units still pull in `hermes/IR/IR.h`, `hermes/IRGen/IRGen.h`, `hermes/Optimizer/`, `BytecodeGenerator.h`, `hermes/BCGen/Exceptions.h`, and `hermes/Utils/Dumper.h` — including the transitive chain `include/hermes/BCGen/HBC/BytecodeFileFormat.h:11` -> `include/hermes/BCGen/FunctionInfo.h:11` -> `hermes/IR/IR.h` that pulls `IR.h` into `HBC.h`, `BCProvider.h`, `Bytecode.h`, `DebugInfo.h`, `DirectBCGen`, and `lib/VM/`.
2. `lib/Sema/SemResolve.cpp` invokes `FlowChecker` (implemented in separate TUs `FlowChecker*.cpp`, `FlowContext.cpp`, etc., `lib/Sema/CMakeLists.txt:10,20-22`) from the same `SemResolve.cpp` TU and `hermesSema` library that defines untyped JS resolution (`resolveAST`, `resolveASTLazy`, `resolveASTInScope`).
3. Neither CMake nor Buck provides a Direct-only runtime VM target/variant parallel to `hermesvmlean` / `HermesCompilerLean`.

**Goal of Step 2:**
1. Decouple all remaining direct and transitive IR, IRGen, Optimizer, IR-Dumper, and FlowChecker header and link dependencies from the shared HBC runtime core, `lib/VM/`, `lib/AST/Context.cpp`, and untyped `lib/Sema/`.
2. Provide a **Direct-only runtime VM** variant in **both CMake and Buck** whose target runtime compilation and linkage exclude all of:
   - `lib/IR/` (`IR.cpp`, `CFG.cpp`, `Instrs.cpp`, `IRBuilder.cpp`, `IRVerifier.cpp`, `TypeContext*.cpp`, etc.)
   - `lib/IRGen/` (`IRGen.cpp`, `ESTreeIRGen*.cpp`, `FlowTypeLowering.cpp`)
   - `lib/Optimizer/` (all pass manager and scalar optimization passes)
   - `lib/Utils/Dumper.cpp`
   - `lib/BCGen/*.cpp` (`RegAlloc.cpp`, `Lowering.cpp`, `PhiLowering.cpp`, `LowerScopes.cpp`, `Exceptions.cpp`, `SerializedLiteralGenerator.cpp`, `LiteralBufferBuilder.cpp`, `OptEnvironmentInit.cpp`, `BackendContext.cpp`)
   - `lib/BCGen/HBC/{ISel,BytecodeGenerator,BytecodeDisassembler,BytecodeFormConverter,LoweringPipelines,Passes,Passes/*,HBCIR}.cpp`
   - `lib/BCGen/SH/`, `lib/TypedLib/`, `lib/AST2JS/`
   - `lib/Sema/{FlowChecker*,FlowContext,FlowRelation,FlowTypeHash,FlowTypesDumper,ASTLowering,ESTreeClone,SemResolve}.cpp`
   Note: this exclusion applies to **target runtime compilation and linkage**. Clean builds from source still build host `hermesc` / `shermes` (which include the IR pipeline) to generate `InternalBytecode.inc` and `ExtensionsBytecode.inc` unless `IMPORT_HOST_COMPILERS` / pregenerated assets are used.
3. On this Direct-only runtime VM, compile and execute untyped JavaScript from source at runtime using **DirectBCGen only**:
   - JSI `evaluateJavaScript()`, `prepareJavaScript()` / `evaluatePreparedJavaScript()`, `Runtime::run()` (`lib/VM/Runtime.cpp:1133`), `eval()`, `new Function()`, lazy compilation, `-Xg3` debugger stepping/breakpoints/variable inspection/`evalInFrame`, and unoptimized `hermes::compileJS()` (both CMake and Buck).
   - N-API `hermes_run_script` (default/direct modes) and unoptimized `hermes_compile_to_bytecode` (CMake, where N-API targets exist; Buck's `HermesAPI` excludes `API/napi/` across all three variants).
   - Note: `API/hermes_abi/hermes_vtable.cpp:476-480` is routing-compatible when linked against `hermesvmdirect_a`, but adding a Direct C ABI library target (changing `API/hermes_abi/CMakeLists.txt:10` or adding `API/hermes_abi/` to Buck) is out of scope for Step 2.
4. Keep the existing **Full** (`hermesvm` / `:HermesCompiler`) and **Lean** (`hermesvmlean` / `:HermesCompilerLean`) targets and the `HERMES_ENABLE_DIRECT_BCGEN=OFF` build 100% functional.

**ABI / ODR guarantees (three distinct tiers):**
1. **Within any consistently configured build** (same feature macros such as `HERMES_ENABLE_DIRECT_BCGEN`, `HERMES_ENABLE_DEBUGGER`, `HERMES_CHECK_NATIVE_STACK`), internal C++ class layouts (`BytecodeModule`, `BytecodeFunction`, `BCProviderFromSrc`, `DebugInfo`, `SemContext`, `Context`) are identical across Full, Direct-only, and Lean variants.
2. **Public exported C / JSI ABI** (`public/hermes/`, `API/hermes/`, `API/napi/`) remains source- and ABI-compatible for existing exported interfaces; in CMake, `libhermesvmdirect.so` exports the same runtime + N-API surface as `libhermesvm.so` (`compileJS` and `hermesNapiCompile` remain separate static libraries, matching Full).
3. **Internal C++ headers** (`Context::persistentIRNamer_`, `CompileFlags::requireIR`) change layout/definition in this commit and require a normal rebuild of internal consumers.

**Out of scope for Step 2 (deferred follow-ups):**
- Removing `lib/Parser/rust-api.cpp` (40 KB) or `lib/AST/{ESTreeJSONDumper,TS2Flow,TransformDecorate,CommonJS}.cpp` (~47 KB), or changing `tools/shermes` to link `hermesvmdirect`.
- Making Full-only CLI tools (`tools/hermes` / `:hermes`, `:hbcdump`, `:hbc-attribute`), IR unit tests (`:HermesUnitTests`), or optimized-`compileJS` consumers (`xplat/diamond/jscore`) Direct-only.
- Changing mobile packaging defaults (`android/build.gradle.kts`, `hermes-engine.podspec`) or enabling `sh_direct_only_vm` by default.
- Supporting `sh_direct_only_vm` on `xplat/shermes/stable`, `xplat/shermes/staging`, or `xplat/jermes` (the new constraint is trunk-only in `xplat/static_h` until the next branch cut).

---

## 2. Architecture: Link-Time Backend Swap

Static Hermes already uses a link-time swap for Lean VM (`hermesHBCBackend` vs. `hermesHBCBackendLean` in CMake; `:HermesCompiler` vs. `:HermesCompilerLean` in Buck). Step 2 adds a third runtime backend (`hermesHBCBackendDirect` in CMake / `:HermesCompilerDirect` in Buck) behind a narrow internal hook header (`lib/BCGen/HBC/HBCIRHooks.h`) so the shared HBC runtime core (`Bytecode.cpp`, `BCProviderFromSrc.cpp`, `HBC.cpp`) is written once (compiled separately into the Full and Direct libraries) with zero Direct code duplication and zero IR header dependencies.

### 2.1 Header and Transitive-Include Decoupling

| File | Current Coupling | Step 2 Change |
|---|---|---|
| `include/hermes/BCGen/FunctionInfo.h` & new `include/hermes/BCGen/FunctionInfoIR.h` | `FunctionInfo.h:11` includes `hermes/IR/IR.h` only for `computeProhibitInvoke` (`:34-45`) and `computeFuncKind` (`:48-57`), pulling `IR.h` transitively into `BytecodeFileFormat.h:11`, `BCProvider.h:11`, `Bytecode.h:11`, `DebugInfo.h:11`, `HBC.h:12`, `DirectBCGen`, and `lib/VM/` (`CodeBlock.h:12-14`, `Callable.cpp:10`). | Keep `enum ProhibitInvoke` and `enum FuncKind` (preserving exact numeric encodings `0, 1, 2` stored in bytecode at `BytecodeFileFormat.h:226-243`) in `FunctionInfo.h` with **no** `#include "hermes/IR/IR.h"`. Move `computeProhibitInvoke` and `computeFuncKind` into `include/hermes/BCGen/FunctionInfoIR.h` (which includes `FunctionInfo.h` and `hermes/IR/IR.h`), and include `FunctionInfoIR.h` from its two callers: `lib/BCGen/HBC/BytecodeGenerator.cpp:135-136` and `lib/BCGen/SH/SH.cpp:438-439`. |
| `include/hermes/VM/Operations.h`, `lib/VM/JIT/arm64/JitEmitter.h`, `lib/VM/JIT/x86-64/JitEmitter.h` | `Operations.h:256` and both JIT emitters use `TypeOfIsTypes`, which previously arrived transitively via `IR.h:17` -> `hermes/FrontEndDefs/Typeof.h:26`. | Add explicit `#include "hermes/FrontEndDefs/Typeof.h"` to `include/hermes/VM/Operations.h`, `lib/VM/JIT/arm64/JitEmitter.h`, and `lib/VM/JIT/x86-64/JitEmitter.h`. |
| `include/hermes/BCGen/HBC/HBC.h` | Line 16 has unused `#include "hermes/Utils/Dumper.h"` (which pulled in `IRVisitor.h`), and relied on transitive `IR.h` for `OptimizationSettings` (`:56`), `SourceErrorManager` (`:120`), and `std::function` (`:122`). | Remove `#include "hermes/Utils/Dumper.h"`. Add explicit `#include "hermes/AST/Context.h"`, `#include "hermes/Support/SourceErrorManager.h"`, and `#include <functional>`. Keep forward declarations `class Module; class Function;`. |
| `include/hermes/BCGen/HBC/BCProviderFromSrc.h` | Relied on transitive `IR.h` for `Context` (`:203`); inline `CompilationData` ctor (`:67-89`) dereferences `M->shareContext()`; inline `allowPersistent()` (`:195-207`) dereferences `compilationData_.M->getContext().isLazyCompilation()`. | Add explicit `#include "hermes/AST/Context.h"`. Move `CompilationData::CompilationData(...)` and `BCProviderFromSrc::allowPersistent() const` out-of-line into `lib/BCGen/HBC/BCProviderFromSrc.cpp`, delegating `M` dereferences through `HBCIRHooks.h`. Keep `std::shared_ptr<Module> M` (valid with forward-declared `class Module;`) and preserve member declaration order (`astContext` before `M` and `semCtx`, `compilationData_` before `module_`, `BCProviderFromSrc.h:36-40,92-100`). |
| `include/hermes/BCGen/SerializedLiteralGenerator.h` | Line 54 uses `std::function` without `#include <functional>` (masked by transitive `IR.h`). | Add `#include <functional>`. |
| `lib/BCGen/HBC/BytecodeStream.cpp:10` | Unused `#include "hermes/BCGen/Exceptions.h"` (`HBCExceptionHandlerInfo` and `ExceptionHandlerTableHeader` come from `BytecodeFileFormat.h:397-403`). | Remove `#include "hermes/BCGen/Exceptions.h"`. |
| `lib/BCGen/HBC/UniquingStringLiteralTable.cpp:10` | Unused `#include "BytecodeGenerator.h"`. | Remove `#include "BytecodeGenerator.h"`. |
| `include/hermes/AST/Context.h:308,600-607` & `lib/AST/Context.cpp:11,59-65` | `Context::persistentIRNamer_` is `std::unique_ptr<irdumper::Namer>`; `Context.cpp` includes `hermes/Utils/Dumper.h` solely for `Context::createPersistentIRNamer()` (only called by `tools/shermes/shermes.cpp:650`) and `~Context()`. | Change `persistentIRNamer_` to `std::shared_ptr<irdumper::Namer>` (type-erased deleter requires no complete `Namer` on destruction or `reset()`). Inline `clearPersistentIRNamer()` as `persistentIRNamer_.reset();`. Move `Context::createPersistentIRNamer()` into `lib/Utils/Dumper.cpp`. Remove `#include "hermes/Utils/Dumper.h"` from `lib/AST/Context.cpp`. |
| `include/hermes/BCGen/HBC/Bytecode.h` & `lib/BCGen/HBC/Bytecode.cpp:15,177-179,356-367,375-381,402-411` | `Bytecode.cpp` includes `hermes/IR/IR.h` for `~BytecodeModule()`, `~BytecodeFunction()`, `BytecodeFunction::isLazy()`, and `ScopedTemplateObjectIDCounter`. | Remove `#include "hermes/IR/IR.h"` from `Bytecode.cpp`. Delegate `~BytecodeModule()`, `~BytecodeFunction()`, and `BytecodeFunction::isLazy()` through `HBCIRHooks.h` (guarded on non-null pointer). Move `ScopedTemplateObjectIDCounter` ctor/dtor into `lib/BCGen/HBC/HBCIR.cpp`. (`Bytecode.cpp:13` includes `SerializedLiteralGenerator.h` only for header-defined `TagType` constants and references zero symbols from `SerializedLiteralGenerator.cpp`.) |

### 2.2 Internal IR Hook Interface (`lib/BCGen/HBC/HBCIRHooks.h`)

All IR/IRGen/Optimizer/BytecodeGenerator logic previously in `Bytecode.cpp`, `BCProviderFromSrc.cpp`, and `HBC.cpp` is factored behind `lib/BCGen/HBC/HBCIRHooks.h` (`namespace hermes::hbc::detail`). Neither `HBCIRHooks.h`, `Bytecode.cpp`, `BCProviderFromSrc.cpp`, nor `HBC.cpp` includes any `hermes/IR/`, `hermes/IRGen/`, `hermes/Optimizer/`, `hermes/Utils/Dumper.h`, or `BytecodeGenerator.h` header.

`HBCIRHooks.h` includes `"hermes/Support/Buffer.h"`, `"hermes/Support/SourceErrorManager.h"`, `"hermes/Utils/Options.h"`, `"llvh/ADT/StringRef.h"`, `<functional>`, `<memory>`, `<string>`, and `<utility>`, and uses the exact class keys (`class FunctionInfo;` matching `include/hermes/Sema/SemContext.h:312`, never `struct`):

```cpp
namespace hermes {
class Context;
class Function;
class Module;
namespace ESTree {
class ProgramNode;
} // namespace ESTree
namespace sema {
class Decl;
class FunctionInfo;
class LexicalScope;
class SemContext;
} // namespace sema
namespace hbc {
class BCProviderFromSrc;
class BytecodeModule;
struct CompileFlags;

namespace detail {

/// Destroy an IR Function owned by a BytecodeFunction (~BytecodeFunction).
/// Contract (Full backend): replaceAllUsesWith(nullptr), detach via
/// eraseFromCompiledFunctionsNoDestroy() or eraseFromParentNoDestroy(), then
/// Value::destroy(F). Called only when F != nullptr.
void destroyFunctionIR(Function *F);

/// \return whether an IR Function is lazy (called only when F != nullptr).
bool isFunctionIRLazy(const Function *F);

/// Reset IR Module after all BytecodeFunctions in the BytecodeModule have been
/// destroyed (BytecodeModule::~BytecodeModule clears functions_ BEFORE calling
/// this hook). Called only when M != nullptr.
void resetModuleForMoreCompilation(Module *M);

/// BCProviderFromSrc.cpp hooks (called only when M != nullptr except create).
std::shared_ptr<Context> shareModuleContext(const Module *M);
bool isModuleLazyCompilation(const Module *M);
Context *getModuleContext(Module *M);
std::pair<std::unique_ptr<BCProviderFromSrc>, std::string>
createBCProviderFromSrcIR(
    const std::shared_ptr<Context> &context,
    const std::shared_ptr<sema::SemContext> &semCtx,
    ESTree::ProgramNode *program,
    SMRange parsedSourceRange,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &opts,
    const std::function<void(Module &)> &runOptimizationPasses,
    const std::function<std::string()> &getErrorString);

/// HBC.cpp hooks (called only for non-Direct functions where Function *F is
/// non-null, except compileLazyFunctionIR which checks F inside).
void compileLazyFunctionIR(
    BCProviderFromSrc *provider,
    uint32_t funcID,
    bool &success,
    std::string &error);
void compileEvalIR(
    std::unique_ptr<Buffer> src,
    BCProviderFromSrc *provider,
    Function *enclosingIRFunc,
    const CompileFlags &compileFlags,
    uint32_t lexicalScopeIdxInParentFunction,
    bool &success,
    std::unique_ptr<BCProviderFromSrc> &result,
    std::string &error);
SMRange getFunctionIRSourceRange(Function *F);
const sema::FunctionInfo *getFunctionIRSemInfo(Function *F);
std::pair<uint32_t, uint32_t> getVariableInfoAtDepthIR(
    sema::Decl *decl,
    sema::LexicalScope *beginLexScope,
    sema::LexicalScope *lexScope);

} // namespace detail
} // namespace hbc
} // namespace hermes
```

**Important shared-`HBC.cpp` invariant for `compileEvalWorker`:** Compiled Direct functions attach `CompiledEval` `DirectFunctionMeta` under `debugMode_` (`DirectFuncEmitter.cpp:599-637`), whereas lazy stubs attach `Lazy` metadata independently of debugging (`DirectFuncEmitter.cpp:433-441,486-503`). When `directMeta == nullptr` (e.g., non-debug compiled Direct functions), shared `HBC.cpp` checks `Function *F = enclosingFunc.getFunctionIR(); if (!F)` and returns `"Unable to find scope data for local eval (generators are unsupported)"` (preserving exact existing behavior from `HBC.cpp:475-482`) BEFORE calling `detail::compileEvalIR(std::move(data->src), provider, F, ...)`. Thus `compileEvalIR` is never called for non-debug Direct functions.

**Three backend implementations (mutually exclusive at link time):**

1. **Full backend — `lib/BCGen/HBC/HBCIR.cpp`** (linked into `hermesHBCBackend` / `:HermesCompiler`):
   - Implements `hbc::hasIRCompiler()` -> `true`.
   - Implements `fullOptimizationPipeline`, `generateBytecodeModule`, `generateBytecodeFunctionLazy`, `generateBytecodeModuleForEval`, and `ScopedTemplateObjectIDCounter`.
   - Implements all `detail::*` hooks with the exact existing IR code moved from `Bytecode.cpp`, `BCProviderFromSrc.cpp`, and `HBC.cpp`.
   - Compiles cleanly whether `HERMES_ENABLE_DIRECT_BCGEN` is `ON` or `OFF`.

2. **Direct-only backend — `lib/BCGen/HBC/HBCDirectOnly.cpp`** (linked into `hermesHBCBackendDirect` / `:HermesCompilerDirect`; requires `HERMES_ENABLE_DIRECT_BCGEN`):
   - Implements `hbc::hasIRCompiler()` -> `false`.
   - Implements `fullOptimizationPipeline(Module &)` as `hermes_fatal("IR optimization pipeline is not available in Direct-only build")` (unreachable via `createBCProviderFromSrc`, which rejects non-null `runOptimizationPasses` first).
   - Deliberately omits `generateBytecodeModule`, `generateBytecodeFunctionLazy`, and `generateBytecodeModuleForEval` (no callers exist in Direct-only runtime builds, so accidental calls fail at link time rather than returning null/false).
   - Implements all `detail::*` hooks with `assert(!F)` / `assert(!M)` and safe no-op / error returns (`"IR compiler is not available in Direct-only build"`).

3. **Lean backend — `lib/BCGen/HBC/HBCStub.cpp`** (linked into `hermesHBCBackendLean` / `:HermesCompilerLean`):
   - Adds `bool hasIRCompiler() { return false; }`. Does not link `HBC.cpp`, `BCProviderFromSrc.cpp`, or `Bytecode.cpp`; all existing Lean error behavior is unchanged.

### 2.3 Public API, Routing Contract, and Debugger Safety

Add to `include/hermes/BCGen/HBC/HBC.h`:
- `bool hasIRCompiler();` — returns `true` only when `HBCIR.cpp` is linked; `false` in Direct-only (`HBCDirectOnly.cpp`) and Lean (`HBCStub.cpp`). (No duplicate `detail::hasIRCompiler()`.)
- `CompileFlags::requireIR{false}` — set when a caller explicitly requests the IR compiler (N-API `hermes_compiler_ir` in `API/napi/hermes_napi.cpp:716-718`).

Complete routing contract in `BCProviderFromSrc::create(...)` (`lib/BCGen/HBC/BCProviderFromSrc.cpp`):

1. **Early rejection when `!hbc::hasIRCompiler()`** (runs before `Context` allocation, `libhermes` parsing, or source parsing):
   ```cpp
   if (!hasIRCompiler()) {
     const char *msg = nullptr;
     if (runOptimizationPasses) {
       msg = "IR optimization pipeline is not available in Direct-only build";
     } else if (compileFlags.requireIR) {
       msg = "IR compiler is not available in Direct-only build";
     }
     if (msg) {
       if (diagHandler) {
         SourceErrorManager sm;
         sm.setDiagHandler(diagHandler, diagContext);
         sm.error(SMLoc{}, msg);
         return {nullptr, "error"};
       }
       return {nullptr, msg};
     }
   }
   ```
   This strictly preserves the documented error-string contract (`HBC.h:112-113`, `BCProviderFromSrc.h:137-138`): when `diagHandler != nullptr`, the error is delivered to `diagHandler` as a locationless `DK_Error` (`SourceMgr::GetMessage` passes `line = 0, col = -1` for invalid `SMLoc{}`, and `diagHandlerAdapter` at `API/hermes/CompileJS.cpp:35-41` adds 1 to column so the callback receives **line `0`, column `0`** — document this locationless `0:0` convention alongside `API/hermes/CompileJS.h:27-28`) and the returned string is `"error"`; when `diagHandler == nullptr`, the returned string is the full message.
2. **Backend selection predicate** (when `HERMES_ENABLE_DIRECT_BCGEN` is defined):
   ```cpp
   const bool tryDirect = !runOptimizationPasses && !compileFlags.requireIR &&
       (compileFlags.directBCGen || !hasIRCompiler());
   ```

| Build Backend | `runOptimizationPasses` | `requireIR` | `directBCGen` | Selected Route |
|---|---|---|---|---|
| Full (`DIRECT_BCGEN=ON`) | non-null | `false` or `true` | `false` or `true` | IR + optimization callback |
| Full (`DIRECT_BCGEN=ON`) | null | `true` | `false` or `true` | Unoptimized IR |
| Full (`DIRECT_BCGEN=ON`) | null | `false` | `true` | DirectBCGen |
| Full (`DIRECT_BCGEN=ON`) | null | `false` | `false` | Unoptimized IR |
| Full (`DIRECT_BCGEN=OFF`) | any | any | any | IR (with callback if non-null) |
| Direct-only (`!hasIRCompiler()`) | non-null | any | any | Error: `"IR optimization pipeline is not available in Direct-only build"` |
| Direct-only (`!hasIRCompiler()`) | null | `true` | any | Error: `"IR compiler is not available in Direct-only build"` |
| Direct-only (`!hasIRCompiler()`) | null | `false` | `true` or `false` | **DirectBCGen** |
| Lean (`HBCStub.cpp`) | any | any | any | Error: `"Lean VM does not support bytecode generation"` |

**Runtime callers checked:**
- **`makeHermesRuntime()` / `evaluateJavaScript()` (`API/hermes/hermes.cpp:2106`), `Runtime::run()` (`lib/VM/Runtime.cpp:1133`):** `runOptimizationPasses == nullptr`, `requireIR == false` -> DirectBCGen seamlessly in Direct-only builds. (`API/hermes_abi/hermes_vtable.cpp:476-480` uses the same unoptimized call site and is routing-compatible if linked against `hermesvmdirect_a`, though its build target remains Full in Step 2.)
- **`prepareJavaScript()` (`API/hermes/hermes.cpp:2223-2285`):** Under default `SmartCompilation` (`API/hermes/hermes.cpp:327-340` also supports forced eager/lazy), small scripts (`< 65,536` bytes) compile eagerly via DirectBCGen, serialize via `BytecodeStream.cpp`, and reload as `BCProviderFromBuffer` (which discards AST/source metadata and does not support `evalInFrame`, matching Full IR behavior). Large scripts (`>= 65,536` bytes) defer compilation to `evaluatePreparedJavaScript()` (`BCProviderFromSrc`), supporting full breakpoints, variable inspection, and `evalInFrame`.
- **Pre-existing debugger safety guard (`include/hermes/BCGen/HBC/DebugInfo.h:318-323` & `lib/VM/Debugger/Debugger.cpp:1138-1140`):** `BytecodeStream` does not serialize the `scopingInfoTable_` side table, so buffer-backed bytecode (`BCProviderFromBuffer` from small eager `prepareJavaScript()` under `HERMES_ENABLE_DEBUGGER=ON`) has an empty `scopingInfoTable_` while `srcLocOpt->envIdx` may be non-zero. Add a `const` helper on `DebugInfo`:
  ```cpp
  bool hasScopingInfoAt(uint32_t envIdx) const {
    return envIdx != 0 && envIdx <= scopingInfoTable_.size();
  }
  ```
  and guard `getScopingInfo()` in `Debugger.cpp:1138-1140` (where `debugInfo` is `const hbc::DebugInfo *`) with `if (!debugInfo->hasScopingInfoAt(srcLocOpt->envIdx)) return llvh::None;` so pausing and requesting lexical info inside an eagerly prepared script never triggers an OOB vector read in `DebugInfo::getScopingInfoAt()`.
- **Global `eval()` / `new Function()` (`lib/VM/JSLib/eval.cpp:39-119`) vs. debugger local `evalInFrame()` (`lib/VM/Debugger/Debugger.cpp:1353-1363`, `eval.cpp:68-95`):** Global `eval()` passes `runOptimizationPasses` only when compiled with `HERMESVM_ENABLE_OPTIMIZATION_AT_RUNTIME` (not defined by default in any build file) and `runtime.optimizedEval == true` (which Direct-only cleanly rejects with `SyntaxError`). Local debugger `evalInFrame()` calls `compileEvalModule` without an optimization callback and always compiles natively via DirectBCGen even if `OptimizedEval=true`. When `DirectEval=false` in Direct-only mode, `requireIR` stays `false` so `eval()` still uses DirectBCGen (update doc comments in `public/hermes/Public/RuntimeConfig.h:174-176` and `API/napi/hermes_napi.h:192-201`).
- **`hermes::compileJS()` (`API/hermes/CompileJS.cpp:75-105`):** `optimize == false` succeeds via DirectBCGen + `serializeBytecodeModule`; `optimize == true` returns `false` and invokes `diagHandler` (if provided) with `"IR optimization pipeline is not available in Direct-only build"`.
- **`hermes_run_script()` (`API/napi/hermes_napi.cpp:665-728`):** `hermes_compiler_default` and `hermes_compiler_direct` succeed via DirectBCGen. `hermes_compiler_ir` sets `compileFlags.directBCGen = false; compileFlags.requireIR = true;` and raises `SyntaxError` after buffer ownership transfer (so the caller's finalize callback runs cleanly on error, matching normal syntax errors).
- **`hermes_compile_to_bytecode()` (`API/napi/hermes_napi_compile.cpp:56-111`):** Retains the existing `optimize && direct_bcgen -> napi_invalid_arg` check (`:59-61`); `optimize == false` succeeds via DirectBCGen; `optimize == true, direct_bcgen == false` raises `SyntaxError`.

---

## 3. Untyped `lib/Sema/` Split (`hermesSemaUntyped` vs. `hermesSema`)

`lib/Sema/SemResolve.cpp` mixes untyped JS semantic resolution with Flow type checking (`FlowChecker`, `ASTLowering`, `FlowTypesDumper`, `semDump`). Note that `SemanticResolver.cpp:2061` calls `mayReachImplicitReturn(node)` (`lib/Sema/SemanticResolver.h:737`, defined in `lib/Sema/CheckImplicitReturn.cpp:392`, which includes only `SemanticResolver.h` and `llvh` headers and brings in zero Flow code), so `CheckImplicitReturn.cpp` belongs in `hermesSemaUntyped`.

1. **`include/hermes/Sema/SemResolve.h`:**
   - Replace `#include "hermes/Sema/FlowContext.h"` with forward declarations:
     ```cpp
     namespace ESTree {
     class FunctionLikeNode;
     } // namespace ESTree
     namespace flow {
     class FlowContext;
     } // namespace flow
     namespace sema {
     class FunctionInfo;
     } // namespace sema
     ```
   - Add explicit `#include "hermes/Sema/FlowContext.h"` to `lib/CompilerDriver/CompilerDriver.cpp`, `tools/shermes/shermes.cpp`, `lib/Sema/SemResolve.cpp`, and (for self-containment) `lib/IRGen/IRGen.cpp` (which currently gets it via `ESTreeIRGen.h:15`).
   - Change the 4-argument untyped `resolveAST(Context &, SemContext &, ESTree::ProgramNode *, const DeclarationFileListTy &)` from an inline wrapper into an out-of-line declaration.
2. **`lib/Sema/SemResolveUntyped.cpp`** (new):
   - Defines `resolveAST(ctx, semCtx, root, ambientDecls)` (constructing `SemanticResolver` with `saveDecls = nullptr`, `compile = true`, `typed = false`, matching `SemanticResolver.h:117-123`), `resolveASTLazy(...)`, `resolveASTInScope(...)`, and `resolveASTForParser(...)`.
   - Zero references to `FlowChecker`, `FlowContext`, `FlowTypesDumper`, `ASTLowering`, or `ESTreeClone`.
3. **`lib/Sema/SemResolve.cpp`:**
   - Retains the 5-argument Flow-aware `resolveAST(ctx, semCtx, flowContext, root, ambientDecls)`, `resolveCommonJSAST`, and `semDump`.
4. **`lib/Sema/CMakeLists.txt`:**
   - `hermesSemaUntyped`: `ASTEval.cpp`, `CheckImplicitReturn.cpp`, `DeclCollector.cpp`, `ScopedFunctionPromoter.cpp`, `SemContext.cpp`, `SemResolveUntyped.cpp`, `SemanticResolver.cpp` (`LINK_OBJLIBS hermesSupport hermesAST`, `PUBLIC HERMES_ENABLE_DIRECT_BCGEN` when enabled).
   - `hermesSema`: `ASTLowering.cpp`, `ESTreeClone.cpp`, `FlowChecker.cpp`, `FlowChecker-expr.cpp`, `FlowChecker-scopetypes.cpp`, `FlowContext.cpp`, `FlowRelation.cpp`, `FlowTypeHash.cpp`, `FlowTypesDumper.cpp`, `SemResolve.cpp` (`LINK_OBJLIBS hermesSemaUntyped`, `PUBLIC HERMES_ENABLE_DIRECT_BCGEN` when enabled).
   - Add `hermesSemaUntyped_obj` alongside `hermesSema_obj` in `hermescompiler` and `hermesvm_a` (`lib/CMakeLists.txt`).

---

## 4. Build System Design (CMake and Buck)

### 4.1 CMake Targets

1. **`lib/BCGen/HBC/CMakeLists.txt`:**
   - Shared IR-free core list `hbc_core_sources`: `HBC.cpp`, `Bytecode.cpp`, `BytecodeStream.cpp`, `BCProvider.cpp`, `BCProviderFromSrc.cpp`, `ConsecutiveStringStorage.cpp`, `DebugInfo.cpp`, `DebugInfoNonLean.cpp`, `SimpleBytecodeBuilder.cpp`, `StringKind.cpp`, `UniquingFilenameTable.cpp`, `UniquingStringLiteralTable.cpp`.
   - `hermesHBCBackend`: `${hbc_core_sources}`, `HBCIR.cpp`, `ISel.cpp`, `BytecodeGenerator.cpp`, `BytecodeDisassembler.cpp`, `BytecodeFormConverter.cpp`, `Passes.cpp`, `LoweringPipelines.cpp`, `Passes/*.cpp`, `${direct_bcgen_sources}`, `LINK_OBJLIBS hermesBackend hermesInst hermesRegex hermesSourceMap hermesAST`.
   - `hermesHBCBackendDirect` (when `HERMES_ENABLE_DIRECT_BCGEN` is `ON`): `${hbc_core_sources}`, `HBCDirectOnly.cpp`, `${direct_bcgen_sources}`, `LINK_OBJLIBS hermesSemaUntyped hermesParser hermesAST hermesFrontEndDefs hermesInst hermesRegex hermesSourceMap hermesSupport`, `PUBLIC HERMES_ENABLE_DIRECT_BCGEN`.
   - `hermesHBCBackendLean`: unchanged.

2. **`lib/CMakeLists.txt`:**
   - Add `hermesSemaUntyped_obj` to `hermescompiler` and `hermesvm_a`.
   - When `HERMES_ENABLE_DIRECT_BCGEN` is `ON`, add **`hermesvmdirect_a` (STATIC)** and **`hermesvmdirect` (SHARED)** mirroring `hermesvmlean_a`/`hermesvmlean`:
     - `hermesvmdirect_a` links: `LLVHSupport_obj`, `${BOOST_CONTEXT_LIB}`, `dtoa_obj`, `hermesapi_obj`, `hermesADT_obj`, `hermesAST_obj`, `hermesFrontEndDefs_obj`, `hermesHBCBackendDirect_obj`, `hermesInst_obj`, `hermesInstrumentation_obj`, `hermesInternalJavaScript_obj`, `hermesParser_obj`, `hermesPlatformUnicode_obj`, `hermesPlatform_obj`, `hermesPublic_obj`, `hermesRegex_obj`, `hermesSemaUntyped_obj`, `hermesSourceMap_obj`, `hermesSupport_obj`, `hermesVMRuntime_obj`, `zip_obj` (+ `INTL_OBJ_LIBS` when `HERMES_ENABLE_INTL`).
     - `hermesvmdirect` links `hermesvmdirect_a` (`-force_load` on Apple, `/WHOLEARCHIVE` on MSVC, `-Wl,--whole-archive` on Linux/ELF), `hermesNapi` when `HERMES_ENABLE_NAPI`, `jsi` when `HERMES_BUILD_SHARED_JSI`, `HERMES_EXTRA_LINKER_FLAGS`, and `PUBLIC HERMES_ENABLE_DIRECT_BCGEN`.
     - Zero `hermesFrontend_obj`, `hermesOptimizer_obj`, `hermesBackend_obj`, `hermesHBCBackend_obj`, `hermesSema_obj`, `hermesSHBackend_obj`, `hermesTypedLib_obj`, or `hermesAST2JS_obj`.

3. **`API/hermes/CMakeLists.txt`:**
   - Keep `compileJS` (`hermesHBCBackend`). When `HERMES_ENABLE_DIRECT_BCGEN` is `ON`, add `compileJSDirect` (`CompileJS.cpp`, `LINK_OBJLIBS hermesPublic hermesHBCBackendDirect`).

4. **`tools/jsi/CMakeLists.txt`:**
   - When `HERMES_ENABLE_DIRECT_BCGEN` is `ON`, add `hermes-jsi-direct` (`LINK_OBJLIBS hermesvmdirect_a timerStats`) and `hermes-jsi-direct-shared` (linking `hermesvmdirect timerStats`), mirroring `hermes-jsi-lean` and `hermes-jsi-lean-shared`.

5. **`unittests/API/CMakeLists.txt`:**
   - When `HERMES_ENABLE_DIRECT_BCGEN` is `ON`, add `APIDirectTests` (`APIDirectTest.cpp`) linking `hermesvmdirect_a` and `compileJSDirect`, plus (when `HERMES_ENABLE_NAPI`) `hermesNapi`, `hermesNapiCompile`, `target_include_directories(APIDirectTests PRIVATE ${PROJECT_SOURCE_DIR}/API/napi)`, and `HERMES_TEST_DIRECT_NAPI=1`.

### 4.2 Buck Targets (`xplat/hermes_common/` and `xplat/static_h/BUCK`)

1. **`xplat/hermes_common/BUCK`:**
   - Add constraint `sh_direct_only_vm` (default `"disabled"`, values `["enabled", "disabled"]`, visibility `["PUBLIC"]`) next to `lean_vm`.
   - Keep **one consistent backend selection across both trunk aliases**: update the trunk arms of `//xplat/hermes_common:HermesCompiler` (`:349,356`) to select `//xplat/static_h:HermesCompilerLean` when `lean_vm[enabled]`, else `//xplat/static_h:HermesCompilerDirect` when `sh_direct_only_vm[enabled]`, else `//xplat/static_h:HermesCompiler` — matching `HermesAPI` 1-to-1 so no consumer depending on both `//xplat/hermes_common:HermesCompiler` and `//xplat/hermes_common:HermesAPI` can ever pull two conflicting compiler archives into one binary.
   - Because `//xplat/hermes_common:{HermesAPI,HermesCompiler}` default to `stable`, Direct-only selection through the common aliases requires trunk (`//xplat/hermes_common:sh_branch[trunk]`); `stable`, `staging`, and `jermes` remain completely untouched and never reference `HermesCompilerDirect`.

2. **`xplat/hermes_common/defs.bzl`:**
   - Add one canonical helper `sh_direct_only_vm_enabled()`:
     ```python
     def sh_direct_only_vm_enabled():
         """Return whether trunk builds select HermesCompilerDirect.
         lean_vm takes precedence over sh_direct_only_vm."""
         return select({
             "fbsource//xplat/hermes_common:lean_vm[enabled]": False,
             "DEFAULT": select({
                 "fbsource//xplat/hermes_common:sh_direct_only_vm[disabled]": False,
                 "fbsource//xplat/hermes_common:sh_direct_only_vm[enabled]": True,
             }),
         })
     ```
   - Update `sh_direct_bcgen_mobile_enabled()` to `selects.or_(sh_direct_only_vm_enabled(), _is_sh_mobile_feature_enabled("fbsource//xplat/hermes_common:sh_direct_bcgen"))`. Thus on Android/iOS:
     - `sh_direct_only_vm[enabled], lean_vm[disabled]` -> `-DHERMES_ENABLE_DIRECT_BCGEN` is automatically enabled everywhere (consistent layouts, zero ODR mismatch).
     - `sh_direct_only_vm[enabled], lean_vm[enabled]` -> `lean_vm` wins; `sh_direct_only_vm_enabled()` is `False`, so Lean mobile builds keep their exact default macro state!

3. **`xplat/static_h/BUCK`:**
   - Extend the existing `HermesCompiler` loop (`BUCK:614-723`) to three variants (`"lean"`, `"direct"`, `"full"`), producing `:HermesCompilerLean`, `:HermesCompilerDirect`, and `:HermesCompiler`:
     - All three share `fast_float` + `dragonbox` headers, `exported_headers`, Boost flags/deps, `preferred_linkage = "static"`, and `compiler_flags` (with `hermes_compiler_oz_flags` on `"full"` and `"direct"`).
     - `"full"` (`:HermesCompiler`) excludes `lib/BCGen/HBC/HBCStub.cpp` and `lib/BCGen/HBC/HBCDirectOnly.cpp` (keeps `HBCIR.cpp`).
     - `"direct"` (`:HermesCompilerDirect`) compiles **only**:
       - `lib/AST/**/*.cpp`, `lib/ADT/**/*.cpp`, `lib/Parser/**/*.cpp`, `lib/Inst/**/*.cpp`, `lib/Support/**/*.cpp`, `lib/SourceMap/**/*.cpp`, `lib/FrontEndDefs/**/*.cpp`, `lib/Regex/**/*.cpp`, `lib/Platform/Unicode/CharacterProperties.cpp`
       - `lib/Sema/{ASTEval,CheckImplicitReturn,DeclCollector,ScopedFunctionPromoter,SemContext,SemResolveUntyped,SemanticResolver}.cpp`
       - `lib/BCGen/HBC/{BCProvider,BCProviderFromSrc,Bytecode,BytecodeStream,ConsecutiveStringStorage,DebugInfo,DebugInfoNonLean,HBC,HBCDirectOnly,SimpleBytecodeBuilder,StringKind,UniquingFilenameTable,UniquingStringLiteralTable}.cpp`
       - `lib/BCGen/HBC/DirectBCGen/**/*.cpp`
       - Omits `:TypedLibInc` / `:TypedLanguageInc`, and sets `exported_preprocessor_flags = ["-DHERMES_ENABLE_DIRECT_BCGEN"]`.
     - `"lean"` (`:HermesCompilerLean`) is unchanged.
   - Update `:HermesAPI` `deps` (`BUCK:1231-1234`):
     ```python
     + select({
         "//xplat/hermes_common:lean_vm[enabled]": [":HermesCompilerLean"],
         "DEFAULT": select({
             "//xplat/hermes_common:sh_direct_only_vm[enabled]": [":HermesCompilerDirect"],
             "DEFAULT": [":HermesCompiler"],
         }),
     })
     ```
   - Note: Full-only Buck targets (`:hermes`, `:hbcdump`, `:hbc-attribute`, `:HermesUnitTests`) require the default `sh_direct_only_vm[disabled]` configuration (just as they require `lean_vm[disabled]` today).
   - Exclude `"unittests/API/APIDirectTest.cpp"` from `:HermesUnitTests` (alongside `APILeanTest.cpp`).
   - Add `:APIDirectTests` (`fb_xplat_cxx_test`):
     - `srcs = [("unittests/API/APIDirectTest.cpp", ["-frtti", "-fexceptions"])]` (matching `:HermesUnitTests` API test flags, with Windows/MSVC handling mirrored from `BUCK:1757-1784`)
     - `header_namespace = ""`, `compiler_flags = hermes_common_compiler_flags`, `preprocessor_flags = ["-DUNIT_TEST"]`
     - `modifiers = ["fbsource//xplat/hermes_common:sh_direct_only_vm[enabled]"]`
     - `platforms = (APPLE, CXX, FBCODE, WINDOWS)`
     - `deps = [":HermesAPI"]`

---

## 5. Verification Plan

1. **Transitive header, archive, and symbol-exclusion proofs (with positive controls):**
   - **Standalone header compile checks:** compile each modified/decoupled header (`HBC.h`, `BCProviderFromSrc.h`, `Bytecode.h`, `BytecodeFileFormat.h`, `BCProvider.h`, `DebugInfo.h`, `FunctionInfo.h`, `Operations.h`, `SemResolve.h`, `SerializedLiteralGenerator.h`, `HBCIRHooks.h`) standalone under both `DIRECT_BCGEN=ON` and `OFF`.
   - **Compiler-generated depfile check (`ninja -t deps`):** assert **zero** `hermes/IR/`, `hermes/IRGen/`, `hermes/Optimizer/`, or `hermes/Utils/Dumper.h` header dependencies across every object in `hermesHBCBackendDirect_obj`, `hermesSemaUntyped_obj`, `hermesAST_obj`, `hermesParser_obj`, and `hermesVMRuntime_obj`.
   - **Build-edge & archive member allowlist:** inspect CMake/Ninja link inputs of `libhermesvmdirect_a.a` (preserving full directory paths) AND verify `ar t libhermesvmdirect_a.a` against an explicit allowlist of expected `.o` basenames — asserting **zero** object files from `lib/IR/`, `lib/IRGen/`, `lib/Optimizer/`, `lib/BCGen/*.cpp`, `lib/BCGen/SH/`, `lib/TypedLib/`, `lib/AST2JS/`, `lib/Utils/`, `lib/Sema/{Flow*,ASTLowering,ESTreeClone,SemResolve}.cpp`, or `lib/BCGen/HBC/{ISel,BytecodeGenerator,BytecodeDisassembler,BytecodeFormConverter,LoweringPipelines,Passes*,HBCIR}.cpp`.
   - **Shared-library link strictness & `nm -C` positive/negative control:** in a **non-ASan** build (plain Debug or Release, since Clang ASan shared libraries intentionally leave `__asan_*` unresolved for the host executable), verify `libhermesvmdirect.so` links cleanly with `-Wl,-z,defs` (zero unresolved symbols). Run `nm -C` positive control on unstripped **`libhermesvm_a.a`** (where `--gc-sections` / hidden visibility cannot drop unused functions) asserting every forbidden symbol matches, and negative checks on **`libhermesvmdirect_a.a`**, **`libhermesvmdirect.so`**, and **`hermes-jsi-direct`** asserting **zero** matches for: `ESTreeIRGen`, `generateIRFromESTree`, `hermes::Module::`, `hermes::IRBuilder::`, `runFullOptimizationPasses`, `BytecodeModuleGenerator`, `runHBCISel`, `FlowChecker`, `FlowContext`, `lowerAST`, `RegisterAllocator`, `LiteralBufferBuilder`, `BytecodeDisassembler`, `IRPrinter`, `generateSH`, `hermes::generateJS`.
   - **Buck target-graph proof (`buck2 cquery` + Android shared-library link):** restrict `cquery` to target-configured compilation/linkage dependencies (excluding execution-platform host tools such as `:hermesc` / `:shermes` used by genrules) and verify `:APIDirectTests` and `:HermesAPI` (under `sh_direct_only_vm[enabled]`) depend on `:HermesCompilerDirect` and do **not** depend on `:HermesCompiler` or `:HermesCompilerLean`; verify `sh_direct_only_vm[enabled]` + `lean_vm[enabled]` selects `:HermesCompilerLean` (and does not force `-DHERMES_ENABLE_DIRECT_BCGEN` on mobile Lean); verify `//xplat/hermes_common:HermesAPI` + `//xplat/hermes_common:HermesCompiler` both resolve to `:HermesCompilerDirect` under `sh_branch[trunk]` + `sh_direct_only_vm[enabled]` (and stay on `stable` by default); run an actual Android `buck2 build` of `:HermesAPI[shared]` (shared library subtarget so all symbols link!) with `sh_direct_only_vm[enabled]`, `sh_direct_bcgen` left off, and explicit `intl` enabled to prove mobile compilation and full native linkage with fbjni/Unicode/Intl while excluding `:HermesCompiler`.

2. **End-to-end runtime test suite (`unittests/API/APIDirectTest.cpp`):**
   - `EXPECT_FALSE(hermes::hbc::hasIRCompiler())`.
   - Default `makeHermesRuntime()` (`DirectBCGen = false`, `DirectEval = true` and `DirectEval = false`) compiles and executes functions, closures, classes/private fields, generators, `async`/`await`, `eval()`, `new Function()`, `$SHBuiltin.call`, deep `+`/`=` chains.
   - **Lazy compilation:** source `>= 65,536` bytes with a `> 160`-byte function containing a deferred duplicate `let` (`let x = 1; let x = 2;`, matching `DirectInfraTest.cpp:643-649`, failing Sema during lazy compilation) and a second `> 160`-byte function containing `import("x")` (failing DirectBCGen during lazy compilation), plus a sibling valid function; verify lazy state before call, sibling executes cleanly, first call to each invalid function throws `SyntaxError`, and repeated call returns the cached error.
   - **Prepared scripts:** small eager `prepareJavaScript()` (`< 65,536` bytes) executes via `evaluatePreparedJavaScript()`, and under `HERMES_ENABLE_DEBUGGER`, pausing at a breakpoint inside a non-global function and calling `getLexicalInfoInFrame` returns empty/unavailable scope info with zero OOB crash (`Debugger.cpp:1138-1180`); large deferred `prepareJavaScript()` (`>= 65,536` bytes) supports breakpoint + variable inspection + `evalInFrame`.
   - **`hermes::compileJS()`:** `optimize = false` succeeds and runs; `optimize = true` returns `false` both without `DiagnosticHandler` and with `DiagnosticHandler` (asserting 1 callback, `DiagnosticHandler::Error`, exact message substring, line `0` / column `0`).
   - **`#ifdef HERMES_ENABLE_DEBUGGER`:** breakpoints, stepping, variable inspection (`getVariableCounts` / `getVariableInfoAtDepth`), `evalInFrame()`, lazy breakpoint resolution, and non-debug local eval returning `"Unable to find scope data"` rather than `"IR compiler is not available"`.
   - **`#ifdef HERMES_TEST_DIRECT_NAPI` (CMake):** `hermes_run_script` (`default` with both `DirectEval=true`/`false`, `direct` succeed; `ir` raises `SyntaxError` and runs buffer finalize callback), `hermes_compile_to_bytecode` (`optimize=false` with `direct_bcgen=false`/`true` succeeds; `optimize=true, direct_bcgen=true` returns `napi_invalid_arg`; `optimize=true, direct_bcgen=false` raises `SyntaxError`).
   - **JIT verification (`#include "hermes/VM/JIT/Config.h"` and `#if !defined(HERMES_ENABLE_DEBUGGER) && HERMESVM_JIT`):** configure `RuntimeConfig` with `withEnableJIT(true)`, `withForceJIT(true)`, and `withAsyncBreakCheckInEval(false)`, evaluate and call a JS function, and verify its `CodeBlock::getJITCompiled()` (`CodeBlock.h:302`) is non-null and executes native code.
   - Also verify Full-build routing (`DirectInfraTest` in `HermesBCGenTests`): `requireIR=true, directBCGen=true` routes to IR (never Direct), and `hasIRCompiler() == true` in Full vs. `false` in `APILeanTests`.

3. **Full matrix builds & tests (and honest host-platform boundary):**
   - CMake ASan+Debug+Debugger+JIT (`DIRECT_BCGEN=ON`, `HERMES_ENABLE_NAPI=ON`): `APIDirectTests`, `hermes-jsi-direct`, `hermes-jsi-direct-shared` (smoke-running JS + `eval()` + `prepareJavaScript()`), `libhermesvmdirect.so`, `HermesBCGenTests`, `APITests`, `APILeanTests`, `NapiTests`, Direct+JIT lit.
   - CMake Debug (`DIRECT_BCGEN=ON`, **`HERMES_ENABLE_DEBUGGER=OFF`**, `HERMESVM_ALLOW_JIT=2`, `HERMES_ENABLE_NAPI=OFF`, non-ASan): `APIDirectTests` (exercising real native JIT via `getJITCompiled() != nullptr`), `-Wl,-z,defs` link check on `libhermesvmdirect.so`, `hermes-jsi-direct-shared`.
   - CMake Debug (`DIRECT_BCGEN=OFF`, both `DEBUGGER=ON` and `DEBUGGER=OFF`, `HERMES_ENABLE_NAPI=ON`): `HermesBCGenTests`, `APITests`, `APILeanTests`, `NapiTests`, `hermes`, `hermesc`, `shermes`.
   - Buck2: `HermesUnitTests`, `APIDirectTests` (x86_64 + `@fbsource//xplat/mode/hermes/linux_arm64`), `lit` (x86_64 + `linux_arm64`), `testsuite_tests_direct`, `testsuite_tests_direct_lazy`, Android `:HermesAPI[shared]` build with `sh_direct_only_vm[enabled]` and Intl enabled, plus `buck2 cquery` checks.
   - **Apple (iOS/macOS) & Windows:** CMake (`-force_load`, `/WHOLEARCHIVE`, `HERMES_BUILD_SHARED_JSI`, `HERMES_ENABLE_NAPI`) and Buck (`platforms = (APPLE, CXX, FBCODE, WINDOWS)`) mirror `hermesvmlean` / `:HermesUnitTests` directly. If Buck RE serves Apple/Windows builds from this Linux container we will run them; otherwise, because no macOS or Windows host is attached, those final links will be reported explicitly as unverified locally (left to Phabricator CI).

4. **Release binary size & Callgrind measurements (vs. pinned `ccb9525a4ba5` baseline):**
   - Measure Release `.text` and stripped binary sizes for `libhermesvm.so` vs. `libhermesvmdirect.so` vs. `libhermesvmlean.so`, and `hermes-jsi` vs. `hermes-jsi-direct` vs. `hermes-jsi-lean`.
   - Verify `HERMES_ENABLE_DIRECT_BCGEN=OFF` `hermes` `.text` delta and Callgrind `Ir` on Full `ON`/`OFF` builds show zero regression vs. `ccb9525a4ba5`.
