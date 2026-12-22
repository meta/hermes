# Direct AST-to-HBC Baseline Compiler

## Problem

When `hermes` executes JavaScript directly from source, it runs the same
offline compiler pipeline designed for ahead-of-time `.hbc` bundles:
full AST → Sema → IRGen → 45 registered optimization passes including the
optional `Auditor` (`Pipeline.cpp:39-112`) → 14 (`-O0`) or 21 (`-O`)
registered module lowering passes (`LoweringPipelines.cpp:27-88`) → global
bitvector-liveness register allocation (`RegAlloc.cpp:689-700,734-830`) →
post-RA lowering (`LoweringPipelines.cpp:102-127`) → instruction selection
with fixed-point `vector::erase` jump shrinking (`ISel.cpp:354-423`,
`BytecodeGenerator.cpp:165-172`).

Measured on x86-64 Release Clang (`-DLIBTINFO_FOUND=OFF -DLIBREADLINE_FOUND=OFF`,
`HERMESVM_ALLOW_JIT=0`) across Octane benchmarks:

| File | Size | `-O` compile | `-O0 -eager` | `parse + sema` | `irgen` | `-O0` backend (`lmod+str+lit+ra+lalloc+isel`) | `-O` vs `-O0` pure exec (`hermes -b`) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `mandreel.js` | 4.8 MB | 6,812 ms | 2,633 ms | 169 ms | 167 ms | 2,272 ms | 2,701 vs 4,740 ms (1.75×) |
| `typescript.js` | 2.4 MB | 1,046 ms | 238 ms | 32 ms | 33 ms | 160 ms | 1,396 vs 2,203 ms (1.58×) |
| `pdfjs.js` | 1.4 MB | 1,599 ms | 445 ms | 34 ms | 66 ms | 339 ms | 340 vs 511 ms (1.50×) |
| `gbemu.js` | 0.5 MB | 177 ms | 64 ms | 10 ms | 13 ms | 39 ms | 462 vs 763 ms (1.65×) |
| `zlib.js` | 0.5 MB | 838 ms | 107 ms | 14 ms | 15 ms | 76 ms | 7,051 vs 12,721 ms (1.80×) |

Two structural bottlenecks prevent existing flags from delivering a 10×
compile speedup without regressing execution:

1. **Unoptimized `-O0` / `-lazy` is still IR-backend-bound.** Even with zero
   optimization passes, `lowerModuleIR` registers 14 module-lowering passes
   (`LoweringPipelines.cpp:27-87`; 13 executed and appeared in `-ftime-report`
   on ES5 Mandreel, totaling 545 ms), `HVMRegisterAllocator` (configured for
   unoptimized allocation at `BytecodeGenerator.cpp:653-658`) only switches to
   `allocateFastPass` when `instructionCount < kFastRegisterAllocationThreshold`
   (250) OR `estimatedMemoryUsage > kRegisterAllocationMemoryLimit` (**10 MiB**,
   `BytecodeGenerator.cpp:29-38`, `RegAlloc.cpp:689-700`) so medium/large
   functions pay for full bitvector liveness (1,312 ms on Mandreel; 1,119 ms on
   146 lazy functions), and `HBCISel` adds 207 ms.
2. **Unoptimized `-O0` bytecode is 1.61× slower to execute (geomean across
   10 Octane benchmarks).** `ESTreeIRGen` allocates every local variable and
   parameter as a heap `Variable` in a `VariableScope`
   (`ESTreeIRGen-func.cpp:881-1011,1100-1196`), `runNoOptimizationPasses` is
   empty (`Pipeline.cpp:181-183`), and `LowerCondBranch` / `CodeMotion` /
   `CSE` / `MovElimination` are gated on `options.optimizationEnabled`
   (`LoweringPipelines.cpp:75-87,107-119`).

An execution-gap decomposition across 10 Octane benchmarks (`mandreel`,
`typescript`, `pdfjs`, `gbemu`, `zlib`, `box2d`, `crypto`, `deltablue`,
`raytrace`, `richards`; precompiled `.hbc`, median of 3 fixed-iteration runs)
shows where the 1.61× gap actually lives:

| Config | Geomean vs `-O` | What changed |
|---|---:|---|
| `-O0` | 1.61× | Heap `Environment` for every local, no lowering opts |
| `-O0` + `simplestackpromotion,scopeelimination,simplemem2reg` | 1.28× | Uncaptured locals in VM registers (53–75% of gap on 7/10 benchmarks, despite uneliminated Phi `Mov`s) |
| Above + `typeinference` | 1.28× | 72–92% of `Add`→`AddN`, **0% interpreter speedup** |
| `-O` + `simplestackpromotion,scopeelimination,simplemem2reg` | **1.09×** | Adds HBC lowering: `GetGlobalObject` hoisting (141× fewer on Mandreel), `LoadConst*` hoisting (5–9× fewer), fused `JLess`/`JNotLess` (65–97% fused), `Mov` elimination — **0.92×–1.04× of `-O` on 7/10 benchmarks** |
| Above + `inlining` | 1.08× | Minimal interpreter impact |
| Full `-O` | 1.00× | Remaining gap on only 3 benchmarks: `raytrace` (100% syntactic `.apply`/`.call` `JmpBuiltinIs`), `zlib` (constant folding / `x\|0`→`ToInt32` / dead literal branches / captured-global load caching), `typescript` (~14%) |

Every major contributor to `-O` interpreter speed—register-allocated
uncaptured locals, hoisted `GetGlobalObject` and hot constants, fused
compare-branches, zero-`Mov` expression emission, `Call1..4`, `UIntSwitchImm`,
and literal buffers—is achievable in a single pass directly from `ESTree` +
`SemContext`, without constructing IR.

## Goals and success criteria

Build a single-pass **Direct AST-to-HBC** baseline compiler
(`lib/BCGen/HBC/DirectBCGen`) that compiles untyped JavaScript directly from
`ESTree` + `sema::SemContext` into an in-memory `hbc::BytecodeModule`,
supporting both fast execution and optional full debugging
(`DebugInfoSetting::ALL`).

- **Compile speed:** Eager compile time (`parse + sema + direct emit`) is at
  least **10× faster than `-O`** (target: 15–30× on Mandreel, TypeScript,
  PDF.js, zlib) and at least **4× faster than `-O0 -eager`**. Lazy
  per-function compile time drops by at least **8×** on Mandreel's 146 lazy
  functions.
- **Execution speed (non-debug mode):** Precompiled `.hbc` execution across
  the 10 Octane benchmarks is within **1.15× geomean of `-O`** (vs. 1.61×
  for `-O0`) without running `TypeInference` or `Inlining`.
- **Optional debugging (`DebugInfoSetting::ALL`, CLI `-Xg3` / API
  `CompileFlags::debug = true`; plus `SOURCE_MAP` via `-g`/`-g2`/`-g3`):** Full
  parity with the existing IR pipeline for source locations, statement
  stepping, `AsyncBreakCheck`, breakpoints (including in lazy functions),
  lexical variable inspection (`getVariableCounts`, `getVariableInfoAtDepth`),
  and debugger local `eval` (`compileEvalModule`), with **zero IR `Module`
  required** for direct-compiled functions.
- **Runtime & JIT compatibility:** Produces standard HBC bytecode (version
  unchanged, no new opcodes) executable by both the interpreter (all debug
  modes, including `DebugInfoSetting::ALL`) and `lib/VM/JIT`
  (`HERMESVM_ALLOW_JIT=2` on non-debug functions without `AsyncBreakCheck`,
  since `JitCompiler` rejects `AsyncBreakCheck`, `JitCompiler.cpp:781`),
  including saturated 2-bit `FunctionHeader::LoopDepth`.
- **Correctness:** Passes `check-hermes`, debugger tests
  (`-DHERMES_ENABLE_DEBUGGER=ON`, `unittests/API/DebuggerTest.cpp` and
  `test/debugger/`), memory-instrumentation builds
  (`-DHERMES_MEMORY_INSTRUMENTATION=ON`), JIT builds (`-DHERMESVM_ALLOW_JIT=2`),
  and test262 parity with the IR pipeline on supported features, via clean
  per-function IR fallback for unsupported constructs.

## Non-goals

- **Typed mode (`-typed` / Flow static types).** Typed code continues to use
  `ESTreeIRGen` and the IR optimizer/SH/HBC pipelines.
- **Bytecode size optimization / delta mode / CommonJS segment splitting.**
  `-emit-binary` with `-O`, `-base-bytecode`, and multi-segment CJS bundling
  remain on the offline IR pipeline (though `-Od` may optionally emit
  serializable `.hbc` for testing and benchmarking).
- **Direct generator / `async` state-machine lowering.** HBC has no `Yield`
  or `Resume` opcodes (`ISel.cpp:1616-1638`); generators and `async`
  functions require CFG suspension/resumption lowering
  (`LowerGeneratorFunction`, `LoweringPipelines.cpp:34`) and use per-function
  IR fallback.
- **Replacing the optimizing compiler.** Direct AST-to-HBC is a fast tier-0
  baseline compiler for running from source (and a foundation for future
  hot-function tier-up or JIT compilation).
- **Non-debugger runtime local `eval`.** Hermes's `DirectEval` opcode always
  performs global eval (`Interpreter-slowpaths.cpp:204-209`, `eval.cpp:145-155`);
  local `eval` is exclusively invoked by `Debugger::evalInFrame`
  (`Debugger.cpp:1346-1355`).

## Background and verified codebase contracts

Every interface that Direct AST-to-HBC consumes or feeds already exists:

1. **Frontend (`lib/Parser`, `lib/AST/TransformAST.cpp`, `lib/Sema`):**
   - `transformASTForCompilation` strips TypeScript (`StripTS`) and lowers
     `async function*` (`TransformAST.cpp:18-35`).
   - `SemanticResolver` resolves every `IdentifierNode` to a `sema::Decl*`
     stored on the node (`SemContext.h:557-570`, `SemanticResolver.cpp:1996-2060`),
     rejects `with` (`SemanticResolver.cpp:757-759`), splits
     `try-catch-finally` into nested `try-catch` inside `try-finally`
     (`SemanticResolver.cpp:771-795`), converts expression-body arrows
     `x => e` to `{ return e; }` (`SemanticResolver.cpp:253-266`), populates
     `LexicalScope::decls` and `LexicalScope::hoistedFunctions`
     (`SemContext.h:246-250`), records Annex B promoted decls
     (`SemContext.h:573-585`), tracks `FunctionInfo::{strict, arrow,
     constructorKind, simpleParameterList, hasParameterExpressions,
     usesArguments, containsArrowFunctions,
     containsArrowFunctionsUsingArguments, numLabels, isProgramNode,
     isStaticBlock}` (`SemContext.h:321-369`), and saves `bindingTableScope`
     on functions/scopes whenever `DebugInfoSetting::ALL` is active
     (`SemanticResolver.cpp:219,1075,1922,2974,3149,3171,3195`).
   - `Decl::customData`, `LexicalScope::customData`, and
     `SemContext::customData1/2` are opaque consumer slots
     (`SemContext.h:209,263,631-636`).

2. **Bytecode encoding and in-memory module (`include/hermes/BCGen/HBC/`):**
   - `BytecodeInstructionGenerator` provides direct `emit<Opcode>(...)`
     methods appending little-endian bytes to `std::vector<opcode_atom_t>`
     and tracking `encodingError_` (`BytecodeInstructionGenerator.h:40-181`).
   - `BytecodeModule` owns `functions_`, `stringTable_`, `stringKinds_`,
     `identifierHashes_`, `bigIntTable_`, `regExpTable_`, `debugInfo_`,
     `literalValueBuffer_`, `objKeyBuffer_`, `objShapeTable_`,
     `numStringSwitchImm_`, `functionSourceTable_`, and `options_`
     (`Bytecode.h:186-260`).
   - `RuntimeModule` interacts exclusively through `BCProviderBase` virtual
     methods and never touches IR (`RuntimeModule.cpp:129-161,177-254`).
     After lazy compilation, `CodeBlock::compileLazyFunction` calls
     `hbc::compileLazyFunction`, refreshes `functionHeader_` and `bytecode_`,
     and calls `runtimeModule_->initAfterLazyCompilation()`
     (`CodeBlock.cpp:264-290`), which incrementally imports only newly
     appended strings/functions/shapes/string-switches
     (`RuntimeModule.cpp:150-161,209-239`).

3. **VM execution contracts (`lib/VM/Interpreter.cpp`, `lib/VM/JIT/JitCompiler.cpp`):**
   - Almost all opcodes take `Reg8` (0..255); only `MovLong` (`Reg32, Reg32`)
     addresses registers `>= 256` (`BytecodeList.def:72-73,169-172`).
   - `Call1`..`Call4` take explicit `Reg8` operands and write `fr.getArgRefUnsafe(-1..2)`
     inside the interpreter (`Interpreter.cpp:1195-1235`). `Call`, `Construct`,
     `CallWithNewTarget`, `CallWithNewTargetLong`, and `CallBuiltin` read
     arguments from the top of the caller's frame in reverse order:
     `arg[i]` at `frameSize - CallerExtraRegistersAtEnd - 1 - i`
     (`Passes.cpp:540-566`, `StackFrameLayout.h:39,54-58`).
   - Environment instructions (`Interpreter.cpp:1671-1801`):
     - `CreateClosure` accepts either `undefined` (null parent env) or an
       `Environment*` (`Interpreter.cpp:1676-1678`).
     - `CreateTopLevelEnvironment` creates an `Environment` with null parent
       (`Interpreter.cpp:1787-1801`).
     - `CreateFunctionEnvironment` reads the parent `Environment*` from the
       callee closure (`Interpreter.cpp:1770-1785`); takes `UInt8` size.
     - `CreateEnvironment` calls `Handle<Environment>::vmcast(&O2REG)` —
       passing `undefined` is **illegal** (`Interpreter.cpp:1759`).
     - `GetParentEnvironment` reads the callee closure's environment and
       encodes it as an object — illegal if the closure has no parent
       environment (`Interpreter.cpp:1734-1745`).
     - All three `Create*Environment` opcodes update
       `FRAME.getDebugEnvironmentRef()` under `HERMES_ENABLE_DEBUGGER`
       (`Interpreter.cpp:1763-1765,1779-1781,1796-1798`).
   - `JitCompiler::compile` reads `NumberRegCount` and `NonPtrRegCount` from
     `FunctionHeader` (`JitCompiler.cpp:608-610`); `0, 0` is valid (identical
     to `-O0` / `allocateFastPass`, `RegAlloc.cpp:639`, `Passes.cpp:841-842`).
     `JitCompiler` rejects `AsyncBreakCheck` (`JitCompiler.cpp:781`), so JIT
     execution targets non-debug functions (`emitAsyncBreakCheck == false`).
   - `FunctionHeader` & `FunctionSourceTable` contracts
     (`BytecodeFileFormat.h:258-269`, `BytecodeGenerator.cpp:99-138,377-421,709-725`,
     `IR.cpp:267-314`, `Function.cpp:165-184`, `CodeBlock.cpp:319-340`,
     `ISel.cpp:2737-2775`):
     - **Lazy-stub `FunctionHeader`:** `FrameSize = 0`, `BytecodeSizeInBytes = 0`,
       `FunctionName`, `ParamCount` (`countExpectedArgumentsIncludingThis`),
       `StrictMode`, `ProhibitInvoke`, `Kind` populated from AST/`FunctionInfo`.
     - **Final compiled `FunctionHeader`:** populates `FrameSize`,
       `BytecodeSizeInBytes = P + B` (excluding alignment padding and switch
       tables), `ParamCount`, `Flags` (`ProhibitConstruct` for arrows, methods,
       accessors, async functions, and generators; `ProhibitCall` for ES6 class
       constructors; `ProhibitNone` otherwise; `Kind = Normal/Generator/Async`;
       `StrictMode`, `HasExceptionHandler`, `HasDebugInfo`), `LoopDepth`
       saturated to `llvh::maskTrailingOnes<uint32_t>(fLoopDepthWidth)` (`3`),
       and property cache sizes (`ReadCacheSize`, `WriteCacheSize`,
       `PrivateNameCacheSize` in `0..255`; allocatable operand cache indices are
       `0..254`, with `PROPERTY_CACHING_DISABLED = 255` serving as both the
       disabled operand sentinel and the maximum header count).
     - **`FunctionSourceTable`:** Sorted strictly ascending by `funcID` with at
       most one entry per `funcID` (`CodeBlock.cpp:319` uses `std::lower_bound`).
       For non-global functions, `SourceVisibility::ShowSource` interns the
       function's source slice (normalizing non-ASCII surrogate UTF-8 identically
       to `BytecodeGenerator.cpp:377-421`) and records `{funcID, strID}`;
       `HideSource` and `Sensitive` record `{funcID, emptyStringID}` (`IR.cpp:267-297`);
       `Default` records no entry. Applies to both eager and lazy functions.

4. **Debugger contracts (`lib/VM/Debugger/Debugger.cpp`, `lib/BCGen/HBC/HBC.cpp`, `lib/BCGen/HBC/DebugInfo.h`):**
   - `DebugScopingInfo` stores `{int64_t envLocation, uint32_t lexicalScopeIdxInParentFunction}`,
     where `forRegister(uint32_t regNum, uint32_t lexScope)` accepts any
     32-bit register index (`DebugInfo.h:38-108`).
   - `Debugger::getVariableInFrame` looks up `srcLocOpt->envIdx` →
     `DebugScopingInfo`, reads `vmcast<Environment>(frameRegs[scopingInfo.getRegister()])`
     (`Debugger.cpp:1145-1147`), queries `cb->getVariableInfoAtDepth(scopeDepth,
     variableIndex, lexScopeIdx)` (`Debugger.cpp:1213-1214`), walks `envDepth`
     parent links on `Environment*`, and returns `env->slot(slotInEnv)`
     (`Debugger.cpp:1229-1233`).
   - `Debugger::evalInFrame` extracts `lv.environment` the same way and calls
     `evalInEnvironment(..., cb, ..., scopingInfo.lexicalScopeIdxInParentFunction())`
     → `hbc::compileEvalModule` (`Debugger.cpp:1322-1356`, `eval.cpp:82-87`).
   - `Debugger::resolveBreakpointLocation` expands lazy functions using
     `hbc::findSMLocFromCoords`, `hbc::findSMRangeForLine`, and
     `CodeBlock::coordsInLazyFunction` (`Debugger.cpp:1426-1465`).
   - Today, `BytecodeFunction::isLazy()` (`Bytecode.h:162`),
     `compileLazyFunctionWorker` (`HBC.cpp:128-142`), `compileEvalWorker`
     (`HBC.cpp:260-294`), `findSMLocFromCoords`/`findSMRangeForLine`/`coordsInLazyFunction`
     (`HBC.cpp:421-498`), and `getVariableCounts`/`getVariableInfoAtDepth`
     (`HBC.cpp:546-675`) all dereference `bcFunc.getFunctionIR()`. Decoupling
     this metadata from `IR::Function*` is essential so Direct AST-to-HBC can
     support both lazy compilation and debugging without allocating an IR
     `Module`.

---

## High-level architecture

### 1. Entry points and flags

Add a new compiler component `lib/BCGen/HBC/DirectBCGen/` with public header
`include/hermes/BCGen/HBC/DirectBCGen.h`:

```cpp
namespace hermes::hbc {

/// Compile an already-parsed, semantically resolved Program directly to a
/// BytecodeModule without constructing Hermes IR (falling back per-function
/// to IR only for constructs that require IR lowering, such as generators).
std::unique_ptr<BytecodeModule> generateBytecodeModuleDirect(
    Context &context,
    sema::SemContext &semCtx,
    ESTree::ProgramNode *program,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &options,
    FileAndSourceMapIdCache &debugIdCache,
    std::shared_ptr<Module> *outFallbackModule = nullptr);

/// Compile a single lazily parsed function directly into an existing
/// BytecodeModule, replacing lazyFuncID on success.
bool generateBytecodeFunctionLazyDirect(
    BytecodeModule &bm,
    Context &context,
    sema::SemContext &semCtx,
    ESTree::FunctionLikeNode *funcNode,
    uint32_t lazyFuncID,
    FileAndSourceMapIdCache &debugIdCache,
    const BytecodeGenerationOptions &options,
    std::shared_ptr<Module> *inOutFallbackModule = nullptr);

/// Compile a debugger local-eval Program directly in the lexical scope of an
/// enclosing function, producing a new BytecodeModule.
std::unique_ptr<BytecodeModule> generateBytecodeModuleForEvalDirect(
    Context &context,
    sema::SemContext &evalSemCtx,
    ESTree::ProgramNode *program,
    const DirectFunctionMeta &enclosingEvalMeta,
    uint32_t lexicalScopeIdxInParentFunction,
    DirectScopeID stoppedDirectScopeID,
    const BytecodeGenerationOptions &options,
    std::shared_ptr<Module> *inOutFallbackModule = nullptr);

} // namespace hermes::hbc
```

Wiring:
- **Compile-time build gate (`HERMES_ENABLE_DIRECT_BCGEN`):**
  - **CMake:** `HERMES_ENABLE_DIRECT_BCGEN` defaults to `ON` (including mobile
    builds, unless explicitly disabled via `-DHERMES_ENABLE_DIRECT_BCGEN=OFF`).
    When OFF, `DirectBCGen/*.cpp` and
    Direct-only hooks in `BCGen`/`IR`/`IRGen`/`Sema`/`CompilerDriver` are
    compiled out, `hermes`/`hermesc`/`hdb` omit `-Od` from usage/help and
    reject `-Od` with an error, and `RuntimeConfig::DirectBCGen` /
    `CompileFlags::directBCGen` fall back to IR compilation. Lit exposes the
    `direct_bcgen` feature (gating `test/BCGen/HBC/Direct/` via `lit.local.cfg`
    and `test/SourceMap/symbolicator-direct-test.sh`).
  - **Buck:** always `ON` on non-mobile (desktop) platforms; defaults `OFF` on
    mobile (`ovr_config//os:android` and `ovr_config//os:iphoneos`, overridable
    via `//xplat/hermes_common:sh_direct_bcgen[enabled]`, matching
    `sh_core_extensions` / `sh_contrib_extensions`).
- **`CompileFlags`** (`include/hermes/BCGen/HBC/HBC.h:31-82`) and
  **`RuntimeConfig`** (`public/hermes/Public/RuntimeConfig.h`): add
  `bool directBCGen{false};` / `EnableDirectBCGen` (both default `false`,
  explicit opt-in; `hdb` likewise defaults to `false` and opts in via
  `-Od`/`--Od`).
- **`CompilerDriver.cpp`:** add `-Od` (`cl::OptLevel::Od`) as an explicit
  opt-in optimization level selecting Direct AST-to-HBC, with smart-lazy
  compilation as the default under `-Od` (overridable via `-eager` or `-lazy`)
  while keeping default `hermes`, `hermesc`, `-O`, `-O4`, `-O0`, and `-Og` on
  the IR pipeline. When `-Od` is passed, `!cl::Typed`,
  `cl::BytecodeFormat == HBC`, `!context->getUseCJSModules()`, and
  `cl::DumpTarget >= DumpBytecode`:
  - If the root `ProgramNode` itself has `hasDirectBCUnsupported` (e.g., a
    top-level Phase-1 ES6 `class`), skip `DirectBCGen` for the entire module
    and run the standard IR pipeline directly (whole-program fallback).
  - Otherwise, skip `generateIRFromESTree` and the optimization pipeline; call
    `generateBytecodeModuleDirect` directly.
  - Skip the unconditional full-file `SHA1` computation at
    `CompilerDriver.cpp:1994-2006` when `cl::DumpTarget == Execute` (saves
    24 ms on Mandreel, 12 ms on TypeScript, 7 ms on PDF.js; `sourceHash_`
    only matters for `-emit-binary` / `-dump-bytecode`).
- **`BCProviderFromSrc::create`** (`BCProviderFromSrc.cpp:90-271`): when
  `compileFlags.directBCGen && !runOptimizationPasses`, apply the same
  whole-program fallback check and otherwise call
  `generateBytecodeModuleDirect` instead of `generateIRFromESTree` +
  `generateBytecodeModule`, keeping `CompilationData::M` null unless a
  per-function IR fallback occurs.

### 2. Minimal `SemanticResolver` additions

Add tiny fields to `include/hermes/Sema/SemContext.h` (zero extra AST walks):

1. On `sema::Decl` (`SemContext.h:192-210`):
   - `bool captured = false;` — set whenever `SemanticResolver::resolveIdentifier`
     (`SemanticResolver.cpp:1996-2025`) or `resolvePrivateName`
     (`SemanticResolver.cpp:2081-2095`) resolves a non-global `Decl` with
     `!declInCurFunction(decl)` (`SemanticResolver.h:510-513`).
   - Must also be copied in `Decl`'s cloning constructor (`SemContext.h:221`).
2. On `sema::LexicalScope` (`SemContext.h:230-285`):
   - `bool hasCapturedDecl = false;` — set alongside `decl->captured = true`,
     and set whenever `registerLocalEval` sets `curScope->localEval = true`
     (`SemanticResolver.cpp:2878`).
3. On `sema::FunctionInfo` (`SemContext.h:291-427`):
   - `bool hasLazyChildren = false;` — set when `SemanticResolver` visits a
     child `FunctionLikeNode` whose body has `isLazyFunctionBody == true`
     (propagated up to enclosing `FunctionInfo`s within the same parse unit).
   - `bool hasDirectBCUnsupported = false;` — set in `SemanticResolver` for
     functions that require per-function IR fallback (generators, `async`,
     Phase-1 ES6 classes).
   - `bool usesThis = false;` — set when `SemanticResolver` visits a
     `ThisExpressionNode` or `SuperNode` in the function.
   - `uint8_t maxLoopDepth = 0;` — updated while visiting `WhileStatement`,
     `DoWhileStatement`, `ForStatement`, `ForInStatement`, `ForOfStatement`,
     **saturated before narrowing** at a shared `static constexpr uint8_t
     kMaxFunctionLoopDepth = 3;` (derived from `FUNC_HEADER_FIELDS`'s 2-bit
     `loopDepth` width in `BytecodeFileFormat.h:258-269` and
     `static_assert`-checked against `BytecodeGenerator.cpp:114-126`) so 256+
     nested loops never wrap and `FunctionHeader::LoopDepth` is accurate for
     `lib/VM/JIT` without needing `LoopAnalysis`.

**Counterexample check on `Decl::captured`:**
- *What about an inner arrow function referencing `this`, `new.target`, or
  `arguments`?* Already tracked by `FunctionInfo::containsArrowFunctions` and
  `containsArrowFunctionsUsingArguments` (`SemContext.h:341-347`). Those
  synthetic captures force the enclosing non-arrow function's root scope to
  materialize a heap environment (see §Scope and Environment Model).
- *What about a function whose AST is parsed lazily (`hasLazyChildren == true`)?*
  Because lazy child bodies were skipped by `LazyParse`, `Sema` has not seen
  their identifier uses. Setting `hasLazyChildren = true` conservatively
  forces all `LexicalScope`s of that outer function to materialize into its
  heap `Environment`. **Leaf functions** (`hasLazyChildren == false` — most
  functions and nearly all hot inner loops) still have exact `decl->captured`
  and keep uncaptured locals in VM registers even under `-lazy`.
- *What about captured declarations in loop bodies (`while`/`do-while`) or loop
  headers (`for (let)`, `for-in`/`for-of`)?* A `while` body's `let x` lives in
  the body `BlockStatement`'s `LexicalScope`, not the loop node itself
  (`SemanticResolver.cpp:600-634,1752-1761`), and `for (let)` / `for-in` /
  `for-of` can capture in the head (`lhs`/`rhs`/`init`/`test`/`update`) as well
  as the body. DirectBCGen therefore inspects all nested `LexicalScope`s and
  closure/lazy presence across the loop's distinct regions (see §Per-iteration
  block-scoped loops below).

### 3. Decoupling lazy and debug metadata from `IR::Function*`

Currently, `BytecodeFunction` holds `Function *functionIR_` (`Bytecode.h:68`)
and `BCProviderFromSrc::CompilationData` holds `std::shared_ptr<Module> M`
(`BCProviderFromSrc.h:40`). To let Direct AST-to-HBC run with `M == nullptr`
for both lazy compilation and full debugging, introduce non-IR metadata structs
in `include/hermes/BCGen/HBC/DirectMeta.h`:

```cpp
/// Opaque ID for a distinct physical Direct Environment layout within a
/// DirectScopeTable (0 = invalid / none). Two physical environments for the
/// same LexicalScope (e.g. a `for (let)` header/outer env vs. its body/inner
/// env) receive DISTINCT DirectScopeIDs.
using DirectScopeID = uint32_t;
static constexpr DirectScopeID kInvalidDirectScopeID = 0;

/// Location of a Decl or synthetic capture inside a materialized Environment.
struct EnvSlotRef {
  /// 1-based materialized environment depth of the owning DirectScopeEntry.
  /// 0 means not present / unset.
  uint32_t envDepth = 0;
  /// Slot index inside that Environment.
  uint32_t slot = UINT32_MAX;

  bool isValid() const { return envDepth != 0; }
};

/// Scope/Decl storage layout for all Direct-compiled functions in ONE
/// SemContext. Each SemContext (root and each eval child) owns its own
/// std::unique_ptr<DirectScopeTable> via SemContext::directScopeTable (never
/// multiplexing SemContext::customData1, which ESTreeIRGen uses for
/// PrivateNameFunctionTable, ESTreeIRGen.h:746).
struct DirectScopeTable {
  /// One entry per materialized physical Environment.
  /// Visible user Decls occupy slots [0 .. numVisibleSlots - 1]; hidden /
  /// synthetic slots occupy [numVisibleSlots .. envSize - 1], matching
  /// VariableScope::assignIndexToVariables()'s partition invariant (IR.cpp:665-702).
  struct ScopeEntry {
    DirectScopeID id = kInvalidDirectScopeID;
    DirectScopeID parentID = kInvalidDirectScopeID;
    /// Owning table of parentID (this table, or an ancestor SemContext's table
    /// when a debugger eval child links into its enclosing SemContext).
    const DirectScopeTable *parentTable = nullptr;
    uint32_t envDepth = 0;          // 1-based materialized depth
    uint32_t numVisibleSlots = 0;   // Visible user Decl slots [0..numVisibleSlots)
    uint32_t envSize = 0;           // Total slots (visible + hidden/synthetic)
    /// Ordered slot descriptors [0..envSize-1]: Decl* for user decls, nullptr
    /// for hidden synthetic slots (this, new.target, arguments, homeObject, etc.).
    llvh::SmallVector<const sema::Decl *, 8> slotDecls{};
  };

  /// Per-DirectScopeID entries (1-based index: entries[id - 1]).
  std::vector<ScopeEntry> scopes;
  /// Map from (DirectScopeID, Decl*) -> slot index in that physical environment.
  /// Keyed by physical DirectScopeID so outer/inner `for (let)` copies never
  /// collide on a single Decl*.
  llvh::DenseMap<std::pair<DirectScopeID, const sema::Decl *>, uint32_t>
      declSlots;
  /// Default mapping from LexicalScope* -> primary DirectScopeID for non-split
  /// scopes (and for `for (let)` outer scope; body scope uses its own ID).
  llvh::DenseMap<const sema::LexicalScope *, DirectScopeID> primaryScopeID;

  /// Root DirectScopeTable owns the lazily created shared fallback Module for
  /// mixed Direct+IR functions in this compilation unit. Child eval
  /// DirectScopeTables hold a shared_ptr reference to the root's fallbackModule
  /// ONLY if a non-root child function inside Direct eval uses mixed fallback
  /// (standalone eval-root fallback creates its own fresh Module owned by the
  /// eval BCProviderFromSrc::compilationData_.M).
  std::shared_ptr<Module> fallbackModule{};
  /// Bridged VariableScopes created by THIS DirectScopeTable inside
  /// fallbackModule in creation order (evalMod scopes live exclusively in
  /// evalMod's own DirectBridgeCache and die wholesale with evalMod).
  /// ~DirectScopeTable() erases each scope's entry from ownerMod's
  /// DirectBridgeCache and destroys unused ones in strict REVERSE creation
  /// order via Module::unpinAndDestroyScopeIfUnused().
  std::vector<std::pair<Module *, std::pair<DirectScopeID, VariableScope *>>>
      ownedBridgeScopes;

  ~DirectScopeTable();
};

/// Synthetic captured state propagated into lazy children and debugger eval.
struct DirectCapturedState {
  EnvSlotRef thisSlot{};
  EnvSlotRef newTargetSlot{};  // Invalid if new.target is constant undefined
  EnvSlotRef argumentsSlot{};
  EnvSlotRef homeObjectSlot{};
  EnvSlotRef clsConstructorSlot{};
  EnvSlotRef clsInstElemInitSlot{};
};

/// Non-IR metadata attached to a BytecodeFunction for lazy compilation and/or
/// DebugInfoSetting::ALL inspection & local eval.
struct DirectFunctionMeta {
  enum class Kind : uint8_t { CompiledEval, Lazy };
  Kind kind;
  SMRange sourceRange;
  sema::FunctionInfo *semInfo = nullptr;
  /// For Lazy functions: parser restart parameters (same fields as
  /// LazyCompilationData in Instrs.h:6492-6531).
  uint32_t bufferId = 0;
  ESTree::NodeKind nodeKind = ESTree::NodeKind::Empty;
  bool strictMode = false;
  bool paramYield = false;
  bool paramAwait = false;
  /// 1-based materialized envDepth visible to this function on entry (0 if none).
  uint32_t incomingEnvDepth = 0;
  DirectScopeID parentDirectScopeID = kInvalidDirectScopeID;
  const DirectScopeTable *parentScopeTable = nullptr;
  /// Function's original/inferred name (needed when compiling a lazy function).
  Identifier originalName{};
  /// Captured state inherited from parent (for Lazy) or persisted for
  /// debugger eval (for CompiledEval, mirroring ESTreeIRGen-func.cpp:1558-1587).
  DirectCapturedState capturedState{};
  bool isArrow = false;
  /// Whether this function has a super binding (homeObjectSlot valid).
  bool hasSuperBinding = false;
};
```

On `DebugScopingInfo` (`include/hermes/BCGen/HBC/DebugInfo.h:38-108`):
- Retain `lexicalScopeIdxInParentFunction_` AND add `DirectScopeID directScopeID_ = kInvalidDirectScopeID;` (0 for IR-compiled functions), including **both** fields in `operator==` and hashing (`DebugInfo.h:96`) so two physical environments for the same `LexicalScope` (e.g., `for (let)` header vs. body) deduplicate distinctly and let `Debugger::getVariableInFrame` and `Debugger::evalInFrame` select the exact physical binding live at the stopped PC!

On `BytecodeFunction` (`include/hermes/BCGen/HBC/Bytecode.h:68-165`):
- Add `std::unique_ptr<DirectFunctionMeta> directMeta_{};`.
- `isLazy()` becomes:
  ```cpp
  bool isLazy() const {
    return (functionIR_ && functionIR_->isLazy()) ||
        (directMeta_ && directMeta_->kind == DirectFunctionMeta::Kind::Lazy);
  }
  ```
- On `BCProviderFromSrc::CompilationData` (`BCProviderFromSrc.h:31-59`):
  - Add `std::shared_ptr<Context> astContext;` (so `Context` stays alive even
    when `M == nullptr`! Previously `Context` was kept alive only via
    `M->shareContext()`).
  - Add `SMRange globalSourceRange{};` populated on **every**
    `BCProviderFromSrc` (eager, lazy, and eval) so `findSMLocFromCoords` and
    `findSMRangeForLine` work with `M == nullptr`.
  - Store a per-module `FileAndSourceMapIdCache fileAndSourceMapIdCache{};` on
    `CompilationData` (never shared across different `BytecodeModule`s — each
    `eval` `BCProviderFromSrc` creates its own fresh cache!).
  - Fix `BCProviderFromSrc::allowPersistent()` (`BCProviderFromSrc.h:164-169`)
    to check **both** legacy IR and Direct contexts:
    ```cpp
    bool allowPersistent() const override {
      if (compilationData_.M &&
          compilationData_.M->getContext().isLazyCompilation())
        return false;
      if (compilationData_.astContext &&
          compilationData_.astContext->isLazyCompilation())
        return false;
      return true;
    }
    ```
    so legacy IR lazy providers (where `astContext == nullptr`) continue to
    return `false`!

**Lifetime / safepoint check (`DESIGN-PRINCIPLES.md` rule 2):**
- **Source-buffer ownership:** Entry points that construct a `Context` with its
  own `SourceErrorManager` (`BCProviderFromSrc.cpp:117,170-173`) own every
  `MemoryBuffer` added via `addNewSourceBuffer`, so retaining `std::shared_ptr<Context>
  astContext` keeps all source bytes backing retained `SMRange`s alive even
  after the caller frees its input string (`unittests/API/DebuggerTest.cpp:450-479`).
  For entry points using a borrowed `SourceErrorManager` (`Context.h:213`), the
  caller remains responsible for the borrowed manager's lifetime, unchanged from
  today.
- **Per-`SemContext` bridge lifetime & deterministic teardown:** Each `SemContext`
  owns its own `std::unique_ptr<DirectScopeTable> directScopeTable`, declared
  **after** `parent_` and **after** all `Decl`/`LexicalScope` arena allocators
  in `SemContext` (`SemContext.h:639-670`). Because C++ destroys members in
  reverse declaration order, `~DirectScopeTable()` runs **first** — while
  `parent_` and this `SemContext`'s own semantic arenas are still alive — and
  every child eval `SemContext` finishes its `~DirectScopeTable()` teardown
  before releasing its `std::shared_ptr<SemContext> parent_`. On `Module`, add
  `bool VariableScope::pinned_` (skipped by `resetForMoreCompilation()`,
  `IR.cpp:978`) and `Module::unpinAndDestroyScopeIfUnused(VariableScope *vs)`
  (clears `pinned_`; if `!vs->hasUsers()`, immediately removes `vs` from its
  scope chain and destroys it directly instead of relying on `SmallPtrSet`
  iteration order in `resetForMoreCompilation()`; otherwise re-inserts `vs`
  into `maybeDeadVariableScopes_` so it is reclaimed once its last user dies).
  `~DirectScopeTable()` iterates `ownedBridgeScopes` in strict **reverse**
  creation order (children before parents), erasing **both** the
  `(this, scopeID)` key and the per-`VariableScope*` declaration map row
  (`declMaps.erase(vs)`) from `ownerMod`'s destination-owned
  `DirectBridgeCache` **before** calling
  `ownerMod->unpinAndDestroyScopeIfUnused(vs)` on each `fallbackModule` scope
  (ensuring zero stale `VariableScope*` or child `Decl*` pointers survive before
  the child's semantic arena is freed). Every destination `Module`
  (`fallbackModule` AND every standalone `evalMod`) owns its own
  `std::unique_ptr<DirectBridgeCache>` (`(DirectScopeTable *, DirectScopeID) ->
  VariableScope*`, per-`VariableScope*` `Decl* -> Variable*`, and
  `GlobalObjectProperty*` map), so destroying `evalMod` frees all its bridge
  entries wholesale without ever storing `evalMod*` pointers in any ancestor
  `DirectScopeTable`! Destruction order on `BCProviderFromSrc` destroys
  `module_` before `compilationData_` (`BCProviderFromSrc.h:64-69`), so no raw
  IR pointer ever dangles.
- **Safepoints:** During lazy compilation or debugger eval,
  `compileLazyFunctionWorker` / `compileEvalWorker` runs C++ compilation inside
  `executeInStack` (no JS GC runs during C++ compilation); after the worker
  returns, `CodeBlock::compileLazyFunction` reloads `functionHeader_` and
  `bytecode_`, and calls `runtimeModule_->initAfterLazyCompilation()`
  (`CodeBlock.cpp:270-287`), which is a separate VM allocation/GC safepoint
  that imports newly appended strings via `MayAllocate` (`RuntimeModule.cpp:150-161`).

---

## Scope, storage, and environment model

Before emitting any bytecode for a function `F` with `sema::FunctionInfo *semInfo`,
run a single O(|decls|) pre-pass over `semInfo->getScopes()` (`SemContext.h:419`).

### Storage decision rule

Let `debugMode = (context.getDebugInfoSetting() == DebugInfoSetting::ALL)`.

A function's root scope `S_root` (combining parameter scope + function body
scope + non-loop inner block/catch/switch scopes, matching `ESTreeIRGen`, which
only calls `makeNewScope` at function entry and block-scoped capturing loops,
`ESTreeIRGen-func.cpp:841`, `ESTreeIRGen-stmt.cpp:314-1143`) materializes a
heap `Environment` if and only if **any** of the following holds:

1. `debugMode == true` (every function except outer generators/async
   materializes an `Environment` containing all listable user decls so
   `Debugger::getVariableInFrame` and `Debugger::evalInFrame` work at every
   PC).
2. `semInfo->hasLazyChildren == true` (lazy child functions have not been
   parsed yet, so any local might be captured later).
3. Any `LexicalScope` belonging to `S_root` has `hasCapturedDecl == true` or
   `localEval == true`.
4. `semInfo->containsArrowFunctions == true` (captures `this`, `new.target`,
   and optionally `arguments`, `ESTreeIRGen-func.cpp:733-770`) or the function
   creates a legacy class / method with `homeObject` needing capture.

When `S_root` **is materialized**:
- Its `envDepth = incomingEnvDepth + 1` and it receives a fresh
  `DirectScopeID` in `DirectScopeTable`.
- **Slot partition invariant (matching `VariableScope::assignIndexToVariables()`,
  `IR.cpp:665-702`):** Visible user `Decl` slots are assigned **first** at
  indices `[0 .. numVisibleSlots - 1]`, and hidden / synthetic slots
  (`FunctionExprName`, `this`, `new.target`, `arguments`, `homeObject`, class
  constructor / instance-element initializer) are assigned **last** at indices
  `[numVisibleSlots .. envSize - 1]`. Every slot's descriptor is recorded in
  `ScopeEntry::slotDecls[0 .. envSize - 1]`.
- Which `Decl`s in `S_root` go into heap `Environment` slots vs. VM registers?
  - If `debugMode || semInfo->hasLazyChildren || scope->localEval`: **all**
    non-global, non-`Special::Arguments` `Decl`s in the scope get sequential
    `envSlot`s in `S_root`'s `Environment` (`0 .. envSize - 1`).
  - Otherwise (fast mode with some captured vars): **only** `decl->captured`
    `Decl`s (plus synthetic arrow/class captures) get `envSlot`s; all other
    uncaptured `Decl`s in the same function **still live in VM registers**!
- Record `ScopeEntry` in `DirectScopeTable::scopes`, map every non-split
  `LexicalScope` belonging to `S_root` in `primaryScopeID`, and record every
  env-backed `Decl` in `DirectScopeTable::declSlots[{scopeID, decl}] = slot`.

When `S_root` **is NOT materialized** (fast mode, no root captured decls, no
lazy children, no arrow captures — the vast majority of functions):
- **Zero root `Create*Environment`** instruction is emitted.
- Every non-global `Decl` belonging to `S_root` gets a direct **VM register**
  (inner block-scoped capturing loops still emit their own per-iteration
  `Create*Environment` as specified in §Per-iteration block-scoped loops below).
- `curEnvDepth = incomingEnvDepth`.
- **Crucial invariant for intermediate non-materializing functions:** If `F`
  itself does not materialize a root environment (`curEnvDepth == incomingEnvDepth`),
  and `F` creates either an inner closure `G` (`CreateClosure`) OR an inner
  capturing loop environment (`CreateEnvironment`):
  - If `incomingEnvDepth == 0`: pass `r_undef` to `CreateClosure`
    (`Interpreter.cpp:1676-1677`), and emit `CreateTopLevelEnvironment` for an
    inner capturing loop!
  - If `incomingEnvDepth > 0`: emit `GetParentEnvironment r_parent, 0`
    (`Interpreter.cpp:1734-1745`) and pass `r_parent` to `CreateClosure` (so
    `G.incomingEnvDepth = F.incomingEnvDepth`, `G.parentDirectScopeID =
    F.parentDirectScopeID`) or as `r_parentEnv` to `CreateEnvironment r_loopEnv,
    r_parent, loopEnvSize`!

### Environment creation instruction selection

Verified against `Interpreter.cpp:1734-1801`:

| Case | Condition | Emitted bytecode |
|---|---|---|
| Root env, no enclosing env | `incomingEnvDepth == 0` | `CreateTopLevelEnvironment r_env, envSize` |
| Root env, has enclosing env, small | `incomingEnvDepth > 0 && envSize <= 255` | `CreateFunctionEnvironment r_env, envSize` |
| Root env, has enclosing env, large | `incomingEnvDepth > 0 && envSize > 255` | `GetParentEnvironment r_tmp, 0`<br>`CreateEnvironment r_env, r_tmp, envSize` |
| Inner loop env (`enableES6BlockScoping`) | `curEnvDepth > 0` | `CreateEnvironment r_loopEnv, r_parentEnv, loopEnvSize` |
| Inner loop env, no enclosing env | `curEnvDepth == 0` | `CreateTopLevelEnvironment r_loopEnv, loopEnvSize` |

Accessing any env-backed `Decl` at `targetDepth = envDepth`:
- Let `delta = curEnvDepth - targetDepth`.
- If `delta == 0` and `curEnvReg` is live in this function:
  emit `LoadFromEnvironment[L] dst, curEnvReg, slot` /
  `StoreToEnvironment[L] curEnvReg, slot, val`.
- Else if `targetDepth <= incomingEnvDepth` (an outer function's environment):
  `parentDelta = incomingEnvDepth - targetDepth` (error if `> 255`, matching
  `ISel.cpp:1968-1971`). **Dominance rule:** never lazily emit a cached
  `GetParentEnvironment` inside a conditional branch and reuse it across
  branches. Either hoist `GetParentEnvironment r_parent_d, parentDelta` into
  `constPrologue_` (strictly dominating `[P, P+B)`, allowed ONLY when
  `parentDelta < incomingEnvDepth` AND `r_parent_d < 256` — `GetParentEnvironment`
  neither allocates nor throws, `Interpreter.cpp:1734-1745`), OR emit
  `GetParentEnvironment` uncached into a temp register at each use site. Then
  emit `LoadFromEnvironment[L]` / `StoreToEnvironment[L]`.
- Else (`targetDepth > incomingEnvDepth`, an outer materialized loop scope in
  the *same* function): use that scope's saved `envReg` directly from the
  active scope stack (zero `GetEnvironment` walk!).

### Per-iteration block-scoped loops (`enableES6BlockScoping`)

When `context.getEnableES6BlockScoping()` is true:
- **`while` / `do-while` (`ESTreeIRGen-stmt.cpp:305-322`):** Check whether ANY
  `LexicalScope` nested inside the loop body has `hasCapturedDecl` OR contains
  any lazy child (`hasLazyChildren`), OR (`debugMode` and the body introduces
  block-scoped `let`/`const` bindings). If so, do **not** fold that body block
  into `S_root`: allocate a fresh per-iteration inner `Environment` (`envDepth =
  outerEnvDepth + 1`, distinct `DirectScopeID`) at the top of each loop
  iteration holding the body's block-scoped declarations, so
  `while (n < 2) { let x = n++; fs.push(() => x); }` gives each closure its own
  `Environment`.
- **`for (let/const init; test; update) body` (`ESTreeIRGen-stmt.cpp:416-729`):**
  Inspect closure/lazy capture separately across the header (`init`/`test`/`update`)
  and `body`:
  - Neither captures (and `!debugMode` with block-scoped decls): plain VM
    registers, zero per-iteration `Environment`.
  - `body` captures only (or `debugMode`): allocate loop-carried outer bindings
    (distinct `outerDirectScopeID`) + fresh per-iteration `r_bodyEnv` (distinct
    `bodyDirectScopeID`) on body entry; copy outer → inner on body entry, and
    copy inner → outer at `update` (the `continue` target!). `DebugScopingInfo`
    carries `outerDirectScopeID` in header and `bodyDirectScopeID` in body.
  - Header (`init`/`test`/`update`) captures (or contains lazy children): emit
    the general `genScopedForLoop` (`ESTreeIRGen-stmt.cpp:589-729`) with
    distinct `initEnv` + per-iteration `iterEnv`, routing `continue` through
    copy-back.
- **`for (let/const lhs in/of rhs) body` (`ESTreeIRGen-stmt.cpp:745-930`):**
  Check closure/lazy capture across `lhs`, `rhs`, AND `body` (plus `debugMode`):
  - Before evaluating `rhs`: allocate and publish a loop-head TDZ initialization
    `Environment` (siblings with the iteration env under the enclosing env!)
    populated with `Empty` for all `let`/`const` decls in `lhs`, so any closure
    created while evaluating `rhs` captures the separate uninitialized TDZ head
    binding rather than an outer variable.
  - On each iteration, **before** evaluating `lhs` destructuring/default
    initializers (e.g., `for (let [x = () => x] of rows) out.push(x)`):
    allocate a fresh per-iteration `Environment` (sibling of the head env under
    the enclosing env, matching `ESTreeIRGen-stmt.cpp:745-930` and reflected
    identically in the IR bridge parent chain!) holding `lhs` + `body` bindings.
- Under `DebugInfoSetting::ALL`, materialize inspectable block/loop
  `Environment`s even when no source closure captures them so stepping inside
  any block or loop exposes its `let`/`const` bindings to the debugger.

### Special bindings: `this`, `new.target`, `arguments`, `globalReturnReg`, TDZ, `const`

- **`this` (`ESTreeIRGen-func.cpp:815-841`, `ESTreeIRGen-expr.cpp:3539-3564`):**
  - Ordinary non-arrow, non-class-constructor functions: emit `LoadParam r_this, 0`
    (strict) or `LoadThisNS r_this` (sloppy, `BytecodeList.def:796`) **once at
    function body entry** (strictly dominating the entire body; never lazily
    inside a branch) whenever `semInfo->usesThis || semInfo->containsArrowFunctions`.
    Under `DebugInfoSetting::ALL`, sloppy `LoadThisNS` (which can allocate/throw
    via `toObject`) is placed **after** root `Environment` creation and its
    debug record.
  - Arrow functions: load `this` from `capturedState.thisSlot` via parent env.
  - Class constructors (Phase 1 via IR fallback; Phase 2 native): base class
    constructors allocate their receiver internally from `new.target.prototype`
    (`GetNewTarget` → `GetById "prototype"` → `NewObjectWithParent`, matching
    `ESTreeIRGen-legacy-class.cpp:1307`) and store/read it through
    `capturedState.thisSlot`; derived constructors load from
    `capturedState.thisSlot` with a TDZ `ThrowIfEmpty` guard before `super()`.
- **`new.target` (`ESTreeIRGen-func.cpp:723-736`, `Debugger.cpp:1333`):**
  - Non-arrow: `GetNewTarget dst` (`BytecodeList.def:324`). Store into
    `capturedState.newTargetSlot` in the root environment whenever
    `semInfo->containsArrowFunctions || (debugMode && isLegacyClassConstructor)`
    (needed for debugger eval in class constructors even with no arrows, since
    `Debugger::evalInFrame` passes `undefined` as incoming `new.target` for
    class frames).
  - Arrow: load from `capturedState.newTargetSlot` if valid, else `undefined`.
- **`arguments` (`SemanticResolver.cpp:267-274,1996-2006`, `Interpreter.cpp:208,269,2577`,
  `ESTreeIRGen-expr.cpp:3265`):**
  - **Non-arrow functions:** Allocate canonical register `r_args` (initialized
    to `undefined` in prologue) whenever `!semInfo->arrow && (semInfo->usesArguments
    || semInfo->containsArrowFunctionsUsingArguments)`.
  - **Canonical short-register invariant:** Always assign `r_args` to a
    dedicated short register `< 256` (in wide mode, `r5` immediately after
    scratch `r0..r4`), and never reuse `r_args` as the `dst` of
    `GetArgumentsPropByVal*`. Because `GetArgumentsPropByValStrict/Loose`
    writes the reified `arguments` object into operand 3 *before* invoking a
    potentially throwing prototype getter, keeping `r_args < 256` ensures it
    never spills and `arguments` identity is preserved even across throwing
    getters!
  - Inside the owning non-arrow function, recognize `arguments.length` →
    `GetArgumentsLength dst, r_args` (`BytecodeList.def:845`) and `arguments[idx]`
    → `GetArgumentsPropByValStrict/Loose dst, idxReg, r_args`
    (`BytecodeList.def:838-839`) **only** when the resolved `Decl*` on the
    `IdentifierNode` satisfies `decl->special == sema::Decl::Special::Arguments`
    and belongs to the current non-arrow function (never by matching `"arguments"`
    by name, so shadowing params/locals use ordinary property access). Any other
    reference to `Decl::Special::Arguments` in that non-arrow function emits
    `ReifyArgumentsStrict/Loose r_args` (`BytecodeList.def:850-851`) and uses
    `r_args` directly. If `semInfo->containsArrowFunctionsUsingArguments`,
    eagerly emit `ReifyArguments* r_args` in the prologue and store `r_args`
    into `capturedState.argumentsSlot`.
  - **Arrow functions:** Arrows have **no** `r_args` and never emit
    `ReifyArguments*`/`GetArgumentsLength`/`GetArgumentsPropByVal*`. **Only**
    when an `IdentifierNode` resolves via `semCtx.getExpressionDecl(id)` to
    `decl->special == sema::Decl::Special::Arguments` (never for a shadowing
    parameter or local such as sloppy `(arguments) => arguments.length`!), load
    the already-reified object from `capturedState.argumentsSlot` via parent
    env and use ordinary property access (`GetById`/`GetByVal`) on it
    (`ESTreeIRGen-expr.cpp:3265`).
- **`globalReturnReg` (`ESTreeIRGen.cpp:207-221,288-299`, `ESTreeIRGen-stmt.cpp:230-234`):**
  - For top-level `Program` and debugger `eval` `Program`, allocate a fixed
    local register `globalReturnReg`, initialize it to `undefined` at function
    entry, store the result of every `ExpressionStatement` into
    `globalReturnReg`, and return `globalReturnReg` in the epilogue.
- **TDZ (`context.getCodeGenerationSettings().enableTDZ`, `ESTreeIRGen.cpp:1486-1608`):**
  - Track a 3-state lattice `{Uninit, MaybeInit, DefInit}` keyed by
    **`PhysicalBindingID`** (unique per local register or `(DirectScopeID,
    envSlot)`, so `for (let)` outer and inner copies never alias in the lattice!).
  - On lexical block or loop-iteration entry: initialize each block-local TDZ
    binding (`Let`, `Const`, `Class`, `ClassExprName`, non-simple `Parameter`)
    to `Empty` (`LoadConstEmpty`) and set its lattice state to `Uninit`
    (resetting prior iterations).
  - On every initialization store (`let x;` storing `undefined`, `let x = e;`,
    `const x = e;`, outer→inner loop copy, `catch` binding): set state to
    `DefInit`.
  - At control-flow joins (`if`/`else`, `switch` fall-through, `catch`/`finally`
    entry — including joining state from every throwing instruction inside the
    guarded `try` — and loop back-edges): join element-wise (`DefInit ⊓ DefInit
    = DefInit`, `Uninit ⊓ Uninit = Uninit`, mixed = `MaybeInit`). For single-pass
    unvisited predecessors (e.g., loop headers or forward-jumped switch cases
    referencing an outer TDZ binding not yet definitely initialized), degrade
    conservatively to `MaybeInit` rather than emitting a false compile error.
  - On read/write of a same-function TDZ binding:
    - `DefInit`: direct access, no `ThrowIfEmpty`.
    - `Uninit` (provably uninitialized on straight-line path): emit IRGen's
      exact diagnostic (`DK_Warning` in `test262` mode, else `DK_Error`,
      `ESTreeIRGen.cpp:1496-1519`) + `ThrowIfEmpty(Empty)`.
    - `MaybeInit`: no compile-time error; emit runtime `ThrowIfEmpty` on the
      actual register or environment slot (`BytecodeList.def:676`).
  - Cross-function reads/writes of captured TDZ bindings always emit runtime
    `ThrowIfEmpty`.
- **Constness (`Decl::getKindConstness`, `SemContext.h:153-184`, `ESTreeIRGen.cpp:1546-1608`):**
  - On assignment to `Constness::Always` (or `StrictModeOnly` in strict mode):
    (1) evaluate RHS first for side effects, (2) run TDZ check if applicable,
    (3) emit `CallBuiltin HermesBuiltin_throwTypeError`.
  - On assignment to `FunctionExprName` in sloppy mode: evaluate RHS for side
    effects and silently drop the result (no-op).

---

## Single-pass register allocation and wide-mode spilling

### Frame layout

Every function frame has four contiguous regions:

```
[0 .. scratchEnd)               // 0 regs in normal mode; 5 regs (r0..r4) in wide mode
[scratchEnd .. fixedLocalEnd)   // Fixed local regs assigned in the O(|decls|) pre-pass:
                                //   - argsReg FIRST (if allocated -> guaranteed short < 256, r5 in wide mode!)
                                //   - envReg(s) (if materialized)
                                //   - thisReg (if used)
                                //   - globalReturnReg (for top-level / eval)
                                //   - uncaptured Decl regs (sibling block scopes share slots)
[fixedLocalEnd .. maxBodyReg)   // Shared pool for expression temps & prologue-cached regs
[maxBodyReg .. frameSize - E)   // Outgoing call args for Call/Construct/CallBuiltin
                                //   (maxCallArgs slots, reverse-indexed from top)
[frameSize - E .. frameSize)    // CallerExtraRegistersAtEnd (E = StackFrameLayout::CallerExtraRegistersAtEnd)
```

**Register ownership classes (preventing aliasing/mutation bugs):**
1. **Immutable cached registers** (`globalObjReg`, `constRegs`, hoisted
   `parentEnvRegs`): marked `isTemp = false, isImmutable = true` in `ExprVal`.
   `freeTemp` asserts `isTemp`; consumers NEVER pass an immutable register as
   `dstReg` or as a writable/`InOut` operand (e.g., `GetPNameList` base or
   `IteratorBegin` source always evaluates/copies into a fresh loop-owned
   register).
2. **Canonical mutable VM state** (`r_args` in its dedicated short register,
   plus loop-owned `for-in` / iterator registers `iter`/`base`/`idx`/`size`
   which are never bound to user JS variables): updated in place by the VM (and
   spilled/written back in wide mode for `for-in`/iterators).
3. **User JS locals (`LocalReg`)**: never mutated in place by `GetPNameList`,
   `IteratorBegin`, or `ReifyArguments*`; those statements always own dedicated
   temp registers for VM state.

**Register pool invariant (zero collision between expression temps and
prologue-cached constants):**

1. In the O(|decls|) pre-pass over `semInfo->getScopes()`, assign fixed local
   registers `[scratchEnd .. fixedLocalEnd)` (always placing `r_args` first so
   `r_args < 256` even in wide mode). Sibling non-overlapping `BlockStatement`
   scopes reuse indices via a simple watermark over the
   `LexicalScope::parentScope` tree.
2. Initialize `nextReg = fixedLocalEnd` and an empty `freeTempRegs` stack:
   - **Allocating an expression temp:** pop from `freeTempRegs` if non-empty,
     otherwise `nextReg++`.
   - **Freeing an expression temp:** assert `isTemp && !isImmutable` and push
     back onto `freeTempRegs`.
   - **Allocating a prologue-cached register (`globalObjReg`, `constReg`, or
     hoisted `parentEnvReg`):** **always** allocate a strictly fresh register
     `uint32_t r = nextReg++` (only while `nextReg < kConstCacheRegLimit`, e.g.
     160, and strictly `< 256`), and **never** push `r` onto `freeTempRegs`.
3. **Safety proof:** Because `nextReg` is strictly monotonic and a
   prologue-cached register `r` never comes from `freeTempRegs`, no earlier
   instruction in `bodyOpcodes_` ever allocated or wrote `r` (preventing an
   earlier dead temp from clobbering a constant initialized in
   `constPrologue_`). Because `r` is never pushed to `freeTempRegs` and is
   marked `isImmutable = true`, no later instruction ever writes `r` either.
   Thus `constPrologue_` initializes `r` once at offset `[0, P)`, and `r`
   remains immutable across the entire function body with zero pre-scan and
   zero wasted frame slots.

### Destination-driven emission and `ExprVal`

```cpp
struct ExprVal {
  enum class Kind : uint8_t {
    Reg,       // Value is in `reg`; `isTemp`/`isImmutable` govern ownership
    Const,     // Materialize on demand (Undefined/Null/Bool/Number/String)
    This,      // `this` (always in entry-dominating thisReg for ordinary fns)
    Arguments, // Special `arguments` object (enables syntactic .length/[i])
    Void,      // Discarded expression (statement context)
  };
  Kind kind;
  uint32_t reg = kInvalidReg;
  bool isTemp = false;
  bool isImmutable = false;
  // Constant payload when kind == Const ...
};
```

Key emission rules:
- `genExpr(node, uint32_t dstReg = kNoReg)`:
  - When `dstReg != kNoReg` (assert `!isImmutable`), single-instruction
    producers (`Add`, `Sub`, `Mul`, `GetById`, `Call*`, etc.) write directly
    into `dstReg`. For `x = a + b` with uncaptured local `x` in `r_x`,
    `genAssignment` passes `dstReg = r_x` to `genBinaryExpr`, emitting
    `Add r_x, r_a, r_b` with **zero `Mov`**.
  - **Alias and evaluation-order safety:**
    - In HBC, arithmetic, bitwise, unary, comparison, and property-load
      opcodes read all input registers before writing `O1REG`, so `dst == src`
      on the final instruction is safe.
    - Pass `dstReg` only to the **final** instruction of a compound expression
      (never to subexpressions `lhs`/`rhs` before all operands are evaluated),
      preventing premature writes to `r_x` in `x = a + (x = 1)`.
    - Whenever an earlier subexpression evaluates to a mutable `LocalReg(r_x)`
      (not a temp or immutable `constCache` reg) and a subsequent
      subexpression in the same operator/call/member/tagged-template expression
      may assign to any local in the current function (contains an
      `AssignmentExpression` or `UpdateExpression`—note a plain call `f(y)`
      cannot mutate an uncaptured local `x`!), copy `r_x` to a temp register
      before evaluating the later subexpression. This handles `x = x + (x = 1)`,
      `f(x, x = 2)`, and `` obj.tag`${obj = other}` `` correctly while keeping
      `x + y`, `x + 1`, `a[i]`, and `x + f(y)` zero-`Mov`.
- **`genCondBranch(expr, Label &onTrue, Label &onFalse, bool fallthroughTrue)`:**
  - Directly handles `!e` (swap labels), `a && b`, `a || b`, `a < b`, `a <= b`,
    `a > b`, `a >= b`, `a == b`, `a != b`, `a === b`, `a !== b` (emitting
    `JLess*`/`JNotLess*`/`JGreater*`/`JNotGreater*`/`JEqual*`/`JNotEqual*`/
    `JStrictEqual*`/`JStrictNotEqual*` directly, honoring JS NaN semantics by
    using `JNotLess` rather than `JGreaterEqual` when inverting `<`!), and
    `typeof x === "string"` (`JmpTypeOfIs`, `BytecodeList.def:978`).
  - **Constant-condition folding & Annex B safety (`ESTreeIRGen-func.cpp:86-119`):**
    `if (0)` / `if (false)` / `while (0)` skips emitting the dead branch ONLY
    when its subtree contains no `FunctionDeclarationNode` (or Annex B promoted
    decl). When entering a block containing an Annex B promoted function
    declaration, emit the closure store to **both** `getDeclarationDecl(id)`
    and `getPromotedDecl(id)` at block entry (never hoisting the store outside
    a skipped branch!), and call `semCtx_.clearPromotedDecls()` on both success
    and error exits that release a lazy AST (`ESTreeIRGen.cpp:420-424`).

### Wide-mode spilling (`> 256` body registers)

Most functions fit in `<= 256` body registers (indices `0..255`). Large
generated functions (e.g., Mandreel) can exceed 256 body registers and must NOT
bail out to slow IR `RegAlloc`.

State machine:
1. **Normal mode (`wideMode == false`):** `scratchEnd = 0`. `maxBodyReg` is an
   exclusive count (`0 .. maxBodyReg - 1`), so normal mode holds while
   **`maxBodyReg <= 256`** (maximum register index `255`; outgoing call args
   above `maxBodyReg` are written via `MovLong` and never need `Reg8`).
   - **Boundary check (`DESIGN-PRINCIPLES.md` rule 4):**
     - `reg == 255` (`maxBodyReg == 256`): valid `Reg8` (`uint8_t`), stays in
       normal mode.
     - `reg == 256` (`maxBodyReg == 257`, first overflow): abort current
       function emission, discard function-local buffers (`bodyOpcodes_`,
       `constPrologue_`, `callArgFixups_`, `exceptionHandlers_`,
       `debugLocations_`, `switches_`), and re-emit **only this function** with
       `wideMode = true`!
     - **Zero duplicate child IDs / metadata on retry:** Any child `funcID`
       reserved for a nested `FunctionLikeNode` during the aborted attempt is
       cached in a function-local `DenseMap<const ESTree::FunctionLikeNode *,
       uint32_t>` and reused verbatim on the wide-mode pass. Child functions,
       `FunctionSourceTable` entries, and `DebugInfo` records are only staged
       into the batch transaction after emission succeeds. Functions with
       `fixedLocalEnd > 220` may enter `wideMode = true` immediately.
2. **Wide mode (`wideMode == true`):**
   - `scratchEnd = 5` (`r0..r4` reserved exclusively as short scratch regs; if
     `r_args` is allocated it occupies `r5`, guaranteed `< 256`).
   - Disable `constCache` growth once `nextReg >= 256` (keep hot constants only
     in short registers `< 256` if `fixedLocalEnd < 200`; never spill constants
     and never hoist `GetParentEnvironment` into `constPrologue_` if `>= 256`).
   - Never emit `Call4` (6 `Reg8` operands); emit `Call` (only 2 `Reg8`
     operands: `dst`, `callee`; args use `MovLong` anyway!).
   - Every HBC instruction emission goes through thin operand helpers:
     - `uint8_t shortIn(uint32_t reg, uint8_t &nextScratch)`: if `reg <= 255`,
       return `reg`; else `uint8_t s = nextScratch++; emitMovLong(s, reg); return s;`.
     - `uint8_t shortOut(uint32_t dst, uint8_t &nextScratch, PendingSpill &out)`:
       write-only (`no` prior reload); if `dst <= 255`, return `dst`; else
       allocate `s = nextScratch++`, record `{dst, s}` to emit `MovLong(dst, s)`
       immediately after the instruction.
     - `uint8_t shortInOut(uint32_t reg, uint8_t &nextScratch, PendingSpill &out)`:
       load `MovLong(s, reg)` before and write back `MovLong(reg, s)` after.
   - **Per-opcode writable / write-only operand table (grounded in
     `Interpreter.cpp` and `Interpreter-slowpaths.cpp`):**
     Write-backs execute in VM order, with the primary result (`O1REG`) written
     **last** so output-aliasing-input preserves exact VM semantics
     (`Interpreter-slowpaths.cpp:497-501`, `Passes.cpp:906-911`):
     - `GetPNameList(iter: Out, base: InOut, idx: InOut, size: InOut)`:
       `base` (`O2REG`) is `InOut` because `caseGetPNameList` boxes primitive
       bases in place (`Interpreter-slowpaths.cpp:478`); `idx` (`O3REG`) and
       `size` (`O4REG`) are pre-initialized to `undefined`/`0` so write-back on
       the nullish early-return path (`465-470`) always writes valid
       `HermesValue`s. Write-back order: `base`, `idx`, `size`, then `iter` last.
     - `GetNextPName(prop: Out, iter: In, base: In, idx: InOut, size: In)`:
       `size` (`O5REG`) is read-only (`Interpreter-slowpaths.cpp:523`).
       Write-back order: `idx`, then `prop` last. Max **5** scratch regs (`r0..r4`).
     - `IteratorBegin(iter: Out, srcOrNext: InOut)`: `iter` (`O1REG`) is
       write-only (no prior reload!); `srcOrNext` (`O2REG`) is `InOut`.
       Write-back order: `srcOrNext`, then `iter` last.
     - `IteratorNext(dst: Out, iter: InOut, srcOrNext: In)`: write-back `iter`,
       then `dst` last.
     - `GetArgumentsPropByValStrict/Loose(dst: Out, key: In, args: InOut)`:
       operand 3 (`args`) is `InOut` in the VM (`Interpreter.cpp:269,2577`),
       never spills because canonical `r_args` is always `< 256` (`r5`) and
       `dst != r_args`.
     - `ReifyArgumentsStrict/Loose(args: InOut)`: canonical `r_args < 256`,
       never spills.
     - `CreateBaseClass(cls: Out, home: Out, env: In)` /
       `CreateDerivedClass(cls: Out, home: Out, env: In, super: In)` (Phase 2):
       both `cls` and `home` are write-only `Out`; write-back `home`, then `cls`.
     - `DefineOwnGetterSetterByVal` (4 `Reg8`), `PutByValWithReceiver` (4 `Reg8`),
       `CreateThisForSuper` (3 `Reg8`), `Call1..3` (3–5 `Reg8`): max **5**
       scratch regs (`r0..r4`).
     - Therefore 5 scratch registers (`r0..r4`) are provably sufficient for
       **every** HBC instruction!

---

## Prepended constant and `GetGlobalObject` prologue

### Why it is required

Our Octane experiment proved that without hoisting `GetGlobalObject` and hot
constants out of loops, bytecode executes 6×–141× more `GetGlobalObject` and
5×–9× more `LoadConst*` instructions, leaving 30%–48% of the `-O0 → -O`
execution gap unclosed.

### Join-point contract (`DESIGN-PRINCIPLES.md` rule 5)

During emission, the function is split into two byte buffers:
- `constPrologue_`: built at function finalization (length `P` bytes).
- `bodyOpcodes_`: built during AST traversal (length `B` bytes).

```
Offset 0 .. P-1  : constPrologue_
                     [GetGlobalObject r_glob]           (at most once)
                     [GetParentEnvironment r_p_d, d]    (only if d < incomingEnvDepth && r_p_d < 256)
                     [LoadConst* r_c0, imm0]            (non-allocating cached constants)
                     ...
Offset P         : --- JOIN POINT ---
Offset P .. P+B-1: bodyOpcodes_
                     [Create*Environment r_env, size]   (if materialized)
                     [LoadThisNS / param/var/hoisted-fn init]
                     [AsyncBreakCheck]                  (if debugMode / emitAsyncBreakCheck)
                     [function body + Ret]
Offset align4(P+B): [UIntSwitchImm / StringSwitchImm jump tables]
```

**Invariants at join point `P`:**
1. **Allowlist of prologue instructions (strictly non-allocating, non-throwing,
   zero GC safepoints):** ONLY `GetGlobalObject`, `GetParentEnvironment` (when
   `d < incomingEnvDepth` and destination `< 256`), and
   `LoadConst{Undefined, Null, True, False, Zero, UInt8, Int, Double}`.
   - **Never** `LoadConstString` / `LoadConstStringLongIndex`: both execute
     `LOAD_CONST_CAPTURE_IP` and call `getStringPrimFromStringIDMayAllocate()`
     (`Interpreter.cpp:3141-3152`), which is a GC safepoint! String literals
     always emit at their original AST evaluation point.
   - **Never** `LoadConstBigInt*` (allocates / can throw `RangeError`,
     `Interpreter.cpp:3169-3185`), **never** `CreateRegExp`, **never** any
     instruction that can allocate, throw, or observe side effects.
2. **Register disjointness:** Every register written by `constPrologue_` is
   never written by `bodyOpcodes_` (`isImmutable = true`) and never reused by
   `freeTempRegs` or `Decl`s. `constPrologue_` reads zero registers.
3. **`ConstKey` bit identity & signed-zero ISel (`ISel.cpp:2009-2023`,
   `BytecodeInstructionGenerator.h:167-179`):**
   - `ConstKey` stores `{Kind, uint64_t bits}`, encoding numbers via
     `llvh::DoubleToBits(val)` with all `NaN`s canonicalized to
     `0xfff8000000000000`. Thus `+0.0` (`0x0`) and `-0.0`
     (`0x8000000000000000`) never collide in the cache.
   - Both prologue and inline numeric constant ISel check `!std::signbit(val)`
     before selecting `LoadConstZero`, `LoadConstUInt8`, or `LoadConstInt`,
     ensuring `-0.0` ALWAYS emits `LoadConstDouble(-0.0)`.
4. **Cache policy & budget:**
   - Always cache `GetGlobalObject` on first global access (if `nextReg < 192`).
   - Cache `undefined`, `0`, `1`, `true`, `false`, `null`, and any **numeric**
     constant (never strings) when `curLoopDepth > 0` OR on its **second**
     occurrence in the function (preventing bloat in straight-line one-shot
     initializers), capped while `nextReg < kConstCacheLimit` (160 in normal
     mode; disabled once `nextReg >= 256` in wide mode).
5. **PC-relative jump invariance:** Every HBC branch (`Jmp*`, `JLess*`, ...,
   `JmpTypeOfIs`, `JmpBuiltinIs*`, `UIntSwitchImm` default/case offsets,
   `StringSwitchImm` default/case offsets) is encoded relative to its own
   instruction offset (`target - inst`). Prepending `P` bytes adds `+P` to
   both `target` and `inst`, leaving every branch offset **unchanged**.
6. **Mandatory post-concatenation steps (in exact order, matching
   `ISel.cpp:467-529` and `BytecodeGenerator.cpp:186-231`):**
   1. Patch `callArgFixups_` inside `bodyOpcodes_` (after overflow-checking
      final `frameSize`).
   2. Build `constPrologue_` (`P = constPrologue_.size()`).
   3. Concatenate `finalOpcodes = constPrologue_ + bodyOpcodes_` (length
      `P + B`).
   4. Shift every `HBCExceptionHandlerInfo::{start, end, target}` by `+P`.
   5. Shift every `DebugSourceLocation::address` in `debugLocations_` by `+P`
      (`envIdx` is an index into the scoping table and is **not** shifted).
   6. For each recorded switch (whose `instBodyOff`, `defaultBodyOff`, and case
      `targetBodyOff` were bound in `bodyOpcodes_` coordinates):
      - Populate `jumpTable_` and `stringSwitchTable_` using PC-relative
        displacements computed in **matching coordinates**:
        `int32_t disp = (int32_t)targetBodyOff - (int32_t)instBodyOff`
        (identically `(targetBodyOff + P) - (instBodyOff + P)`).
      - Compute `uint32_t instFinalOff = instBodyOff + P`, and **while
        `finalOpcodes.size() == P + B` (BEFORE appending padding or tables!)**:
        - For each `UIntSwitchImm`: patch via
          `updateTableOffset(instFinalOff + 2, startOfTable * sizeof(uint32_t), instFinalOff)`.
        - For each `StringSwitchImm`: patch via
          `updateTableOffset(instFinalOff + 6, jumpTable_.size() * sizeof(uint32_t) +
          startOfTable * sizeof(StringSwitchTableCase), instFinalOff)`.
   7. **Then** call `bytecodeGenerationComplete()` to record
      `FunctionHeader::BytecodeSizeInBytes = P + B` (strictly excluding
      alignment padding and inline tables) and append 4-byte-aligned
      `jumpTable_` followed by `stringSwitchTable_` (the interpreter aligns
      `(uint8_t*)ip + op2` to 4 bytes at `Interpreter.cpp:3103-3104`).
7. **Debug contract over `[0, P)`:**
   - `constPrologue_` records zero `DebugSourceLocation` entries.
   - Function start `DebugSourceLocation` has `address = 0, statement = 0,
     envIdx = 0` (`DebugInfo.cpp:211`).
   - Because `constPrologue_` cannot allocate or throw and has no
     `AsyncBreakCheck` or `Debugger` opcode, the debugger can never pause
     inside `[0, P)`.

---

## Outgoing calls, strings, literals, control flow, and peepholes

### Outgoing calls

Let `argCount` = `1 + numExplicitArgs` (index 0 is `thisArg`).
Update `maxCallArgs = std::max(maxCallArgs, argCount)` for **every** call
(including `Call1..4`, because `Interpreter.cpp:1199-1232` writes
`fr.getArgRefUnsafe(-1..2)` into the top of the caller's frame!).

1. **Fast path (`Call1`..`Call4`):** When `!isConstruct && !hasCustomNewTarget
   && !isBuiltin && argCount >= 1 && argCount <= 4` (and `argCount <= 3` in
   wide mode):
   - Evaluate `callee`, `thisArg`, and explicit args left-to-right into regs
     (protecting mutable locals per the alias rule above).
   - Emit `Call1..4 dst, callee, arg0[, arg1[, arg2[, arg3]]]` directly.
2. **General path (`Call`, `Construct`, `CallWithNewTarget`,
   `CallWithNewTargetLong`, `CallBuiltin`, `CallBuiltinLong`):**
   - **Spread calls and spread `new`** (`f(...args)` / `new C(...args)`,
     `ESTreeIRGen-expr.cpp:3453-3460`, `HermesBuiltin.cpp:693`): evaluate
     `callee` (and `thisVal` for calls), build the spread argument array via
     `NewArray` + `HermesBuiltin_arraySpread`, then emit
     `CallBuiltin HermesBuiltin_apply` with **2 explicit arguments**
     `{callee, args}` for `new C(...args)` (construct mode) or **3 explicit
     arguments** `{callee, args, thisVal}` for `f(...args)` (call mode).
   - **Non-spread calls and non-spread `new`:**
     1. Evaluate `callee`, `newTarget` (if custom), `thisArg` (for calls — NOT
        yet for `new`), and all explicit arguments `arg[1..N]` left-to-right
        into normal temp/local registers **first**. *(This guarantees nested
        calls like `f(a,b,c,d,g(1,2,3,4,5))` cannot overwrite outer outgoing
        arg slots before the outer call executes!)*
     2. For non-spread **`new C(a, b)`** (`ESTreeIRGen-expr.cpp:3445-3451`,
        `ISel.cpp:2182-2205`): **after** explicit arguments finish evaluating
        and **before** copying outgoing arguments, emit
        `CreateThisForNew(thisObj, callee, protoReadCacheIdx, shapeIdx)` (all
        4 operands: destination `thisObj`, `callee`, prototype
        `acquirePropertyReadCacheIndex()`, and `shapeIdx`) and set
        `argRegs[0] = thisObj`!
     3. Immediately before the call opcode, copy outgoing arguments
        `argRegs[0..argCount-1]` (skipping `i == 0` for `CallBuiltin*`, which
        implicitly sets `this = undefined`, `BytecodeList.def:634`):
        - Emit `offset_t opLoc = emitMovLong(0, argRegs[i]);`
        - Record `callArgFixups_.push_back({opLoc + 1, i});` (fixed 4-byte
          `dst` at `opLoc + 1`).
     4. Emit the call/construct opcode:
        - `isBuiltin`: `CallBuiltin` (`argCount <= 255`) or `CallBuiltinLong`.
        - `isConstruct && callee == newTarget && argCount <= 255`:
          `Construct(retVal, callee, argCount)` followed immediately by
          **`SelectObject(dst, thisObj, retVal)`** (`ISel.cpp:2198`, so object
          returns win while primitive returns fall back to `thisObj`).
        - `!isConstruct && !hasCustomNewTarget && argCount <= 255`: `Call`.
        - `argCount <= 255`: `CallWithNewTarget` (followed by
          `SelectObject(dst, thisObj, retVal)` when `isConstruct`).
        - `argCount > 255`: explicitly materialize `undefined` into a register
          for `newTarget` (`op3`) on plain calls (or the actual `newTarget` on
          construct calls), materialize `argCount` into a register (`op4`), and
          emit `CallWithNewTargetLong(retVal, callee, newTargetReg, argCountReg)`
          (`BytecodeList.def:605`; followed by
          `SelectObject(dst, thisObj, retVal)` when `isConstruct`).
   - At function end, using widened `uint64_t` arithmetic before narrowing:
     - `uint64_t outgoing = maxCallArgs ? (uint64_t)maxCallArgs + StackFrameLayout::CallerExtraRegistersAtEnd : 0;`
     - `uint64_t frameSize64 = (uint64_t)maxBodyReg + outgoing;`
     - Overflow check: reject if `maxCallArgs > 0 && StackFrameLayout::callerOutgoingRegisters(maxCallArgs - 1) == UINT32_MAX`, OR if `frameSize64 > UINT32_MAX - StackFrameLayout::CalleeExtraRegistersAtStart` (matching `Interpreter.cpp:1184,1323` and `StackFrameLayout.h:44-57` adding `CalleeExtraRegistersAtStart` before `allocStack`), reporting a compile error on `SourceErrorManager` before patching any `callArgFixups_`.
     - Otherwise `uint32_t frameSize = (uint32_t)frameSize64`,
       `lastArgReg = frameSize - StackFrameLayout::CallerExtraRegistersAtEnd - 1`,
       and patch each fixup `{dstOff, i}` with `lastArgReg - i` in little-endian.

### Single-pass string table and literal buffers

- **Strings:** Add `uint32_t addStringAndGetID(llvh::StringRef str, bool isIdentifier)`
  to `StringLiteralTable` (`UniquingStringLiteralTable.h:115`,
  `UniquingStringLiteralTable.cpp:53-129`), returning the index assigned to
  `str` in `stringsKeys_`.
  - When used with `OptimizeMode::None` (`appendStorageLazy`,
    `UniquingStringLiteralTable.cpp:327-341`), indices are never reordered, so
    every returned ID is final immediately.
  - **Non-identifier → identifier upgrade check:** If `"foo"` is first emitted
    as a string literal (`id = k`, `isIdentifier_[k] = false`) and later as a
    property key (`isIdentifier = true`):
    - If `k >= storage_.count()` (same compilation unit): `addString` sets
      `isIdentifier_[k] = true` in place and returns `k`. Existing
      `LoadConstString(k)` stays valid because `LoadConstString` works on
      identifier entries.
    - If `k < storage_.count()` (earlier lazy compilation batch): `addString`
      appends a new entry `newIdx` with `isIdentifier_[newIdx] = true` and
      returns `newIdx` (`UniquingStringLiteralTable.cpp:108-117`). Existing
      `LoadConstString(k)` in previously compiled functions stays valid.
  - Cache `UniqueString* -> uint32_t` in two small pointer-keyed `DenseMap`s
    (`identIDCache_`, `stringIDCache_`) per compilation unit so repeated
    identifiers avoid `StringRef` hashing altogether.
  - At the end of initial compilation (or each lazy batch), call:
    ```cpp
    uint32_t startIdx = strings.getStringTableView().size();
    strings.populateStorage(StringLiteralTable::OptimizeMode::None);
    bm.appendStringMetadataFromStringTable(startIdx);
    ```
    (Works identically for both eager and lazy batches!)
- **Array / Object literal buffers:**
  - Ensure `bm.getObjectShapeTableSize() > 0` by initializing entry `0` as
    `{0, 0}` (`SHAPE_TABLE_CACHING_DISABLED`, `LiteralBufferBuilder.cpp:152-155`).
  - Add direct append helpers on `BytecodeModule` (wrapping
    `SerializedLiteralGenerator`'s tag/value byte format,
    `SerializedLiteralGenerator.h:23-85`) that operate directly on AST literals
    (no IR `Literal*` allocation!):
    - **`genArrayExpr`:** Collect the leading prefix of serializable constant
      elements (`null`, `true`, `false`, numbers, strings; stop at `undefined`,
      `BigInt`, holes, non-literals, or `UINT16_MAX`, matching
      `LimitAllocArray`, `Lowering.cpp:378-420`). If non-empty, append directly
      to `bm`'s `literalValueBuffer_` and emit `NewArrayWithBuffer[Long]`; emit
      remaining elements with `DefineOwnInDenseArray[L]` / `DefineOwnByIndex[L]`.
      Empty/non-constant arrays emit `NewArray` + stores; spread arrays emit
      `HermesBuiltin_arraySpread` / iterator loop.
    - **`genObjectExpr`:** Same key deduplication / `__proto__` validation /
      getter-setter / numeric-key detection as `ESTreeIRGen::genObjectExpr`
      (`ESTreeIRGen-expr.cpp:2115-2220`) and `LowerAllocObjectLiteral`
      (`Lowering.cpp:152-247`): serialize constant key/value pairs directly
      into `objKeyBuffer_`, `literalValueBuffer_`, and `objShapeTable_`, emit
      `NewObjectWithBuffer[Long]` (or `NewObjectWithBufferAndParent`), and patch
      non-literal values via `PutOwnBySlotIdx[L]` (before first numeric key) or
      `PutById*` / `DefineOwnByIndex[L]` (after).
    - **`new Foo(...)` (`CreateThisForNew`):** Pass `SHAPE_TABLE_CACHING_DISABLED`
      (`0`) or allocate a fresh `{0, 0}` shape table entry when
      `objShapeTable_.size() <= UINT16_MAX` so constructor hidden-class caching
      stays active! *(Allocating a `{0, 0}` shape entry for `CreateThisForNew`
      is 1 `push_back` and preserves hidden-class preallocation on OOP
      benchmarks like DeltaBlue/Box2D/RayTrace!)*
- **Phase 1 runtime protocols for RegExp, tagged templates, array destructuring,
  and BigInt:**
  - **RegExp literals (`ESTreeIRGen-expr.cpp:3130-3177`):** Emit `CreateRegExp`
    (with `bm.addRegExp(...)`). If `context.getCompiledRegExp(pattern, flags).getMapping().size() > 0`,
    iterate `regexp.getOrderedGroupNames()` in exact order, encode each group
    name with `convertUTF16ToUTF8WithSingleSurrogates`, construct the
    null-prototype mapping object (`NewObjectWithParent(null)` with numeric
    indices or arrays for duplicate mutually-exclusive capture group names),
    and emit `CallBuiltin HermesBuiltin_initRegexNamedGroups(re, mappingObj)`.
  - **Tagged template literals (`ESTreeIRGen-expr.cpp:3653-3723`,
    `PeepholeLowering.cpp:133-145`, `RuntimeModule.h:453-470`):**
    - Track per-site template IDs on `BytecodeModule`:
      `llvh::DenseMap<const char *, uint32_t> directTemplateSiteIDs_` +
      `uint32_t nextTemplateObjectID_ = 0;`, keyed by the AST
      `TaggedTemplateExpressionNode`'s `SMLoc` pointer (`siteLoc.getPointer()`).
      Because `SourceErrorManager` retains the source buffer, the same call
      site gets the exact same `templateObjID` across wide-mode retries and
      lazy re-parses, while two distinct `` tag`x` `` sites get distinct IDs
      (preserving ES spec `tag\`x\` === tag\`x\` -> false` while repeated
      execution of one site reuses its cached object). When a mixed batch
      invokes IR fallback inside a `BytecodeModule`, scope `fallbackModule`'s
      `templateObjectMap_` to the destination `BytecodeModule` (swapping in a
      per-`BytecodeModule` raw-string map owned by `bm`, seeded from
      `bm.nextTemplateObjectID_` and advancing `bm.nextTemplateObjectID_`
      afterward!) so mixed Direct evals sharing `fallbackModule` across
      different `BytecodeModule`s never reuse an earlier module's template IDs
      (noting that IR fallback itself retains `IR.cpp:836`'s raw-string dedup
      parity exception).
    - Emit `CallBuiltin HermesBuiltin_getTemplateObject(id, dup, raw...,
      cooked...)` with `undefined` for invalid cooked escape sequences.
    - **Evaluation order (ES spec):** Evaluate `Expr->_tag` (and receiver
      `obj` for `MemberExpression`, copying mutable locals into owned temp
      registers `calleeTemp`/`thisTemp`) **before** evaluating
      `templateLit->_expressions` so substitutions like `` obj.tag`${obj = other}` ``
      cannot clobber the evaluated tag or receiver. *(Note: existing
      `ESTreeIRGen-expr.cpp:3698-3716` evaluates substitutions before `Expr->_tag`;
      Direct intentionally follows ES spec, so differential tests must not
      treat that ordering difference as a Direct bug.)*
  - **Array destructuring (`ArrayPattern`, `ESTreeIRGen.cpp:853-1031`):**
    - Emit `IteratorBegin(iter, srcOrNext)` **outside** this pattern's own
      iterator-close `SurroundingTry` (note: if this `ArrayPattern` is nested
      inside an **outer** `ArrayPattern`, the outer pattern's `SurroundingTry`
      remains active while the inner pattern acquires and advances its own
      iterator!).
    - For each element `target = default`:
      1. If `target` is a side-effectful member lvalue (`obj[prop]`), evaluate
         `obj` and `prop` **inside** this pattern's `SurroundingTry` **before**
         advancing the iterator (`ESTreeIRGen.cpp:916-945`).
      2. Temporarily close **only** this pattern's own `SurroundingTry` span
         around `IteratorNext(val, iter, srcOrNext)` (keeping any outer
         pattern's handler open!), then reopen this pattern's span for default
         initializer evaluation and assignment store.
    - On catch in this pattern's handler: check `JmpUndefined iter` (closing
      only if still active), call `IteratorClose(iter, /* ignoreInnerException */ true)`
      so the original exception is preserved, and rethrow (`Throw`).
    - On normal completion after the pattern (when `!done`): check
      `JmpUndefined iter` and call `IteratorClose(iter, /* ignoreInnerException */ false)`.
  - **BigInt literals (`ISel.cpp:2027-2050`, `Interpreter.cpp:3169-3185`):**
    Emit the `bigint::tooManyBytes` compile-time warning at the AST node's
    `SMLoc`, intern via `bm.addBigInt(...)`, and emit
    `LoadConstBigInt[LongIndex]` at the AST use site (never in `constPrologue_`),
    recording a valid throwing debug location.

### Control flow, switches, and exception handlers

- **Labels:**
  ```cpp
  struct Label {
    uint32_t offset = kUnbound;
    llvh::SmallVector<uint32_t, 2> patchList;
  };
  ```
  - Backward jump (`label.offset != kUnbound`): compute `int32_t rel =
    (int32_t)label.offset - (int32_t)curLoc`. Emit short `Addr8` opcode if
    `-128 <= rel && rel <= 127`, else `*Long` (`Addr32`). Zero fixups!
  - Forward jump (`label.offset == kUnbound`): emit `*Long(0)` and push
    `instLoc` onto `label.patchList`. `bindLabel` patches every `instLoc + 1`
    (4-byte `Addr32` operand) in O(1). **No `shrinkJump` / `vector::erase`.**
  - Break/continue targets live in a flat `SmallVector<GotoLabel, 4>` indexed
    by `ESTree::LabelDecorationBase::getLabelIndex()`, sized to
    `semInfo->numLabels` (`SemContext.h:368`).
- **Switch statements (`SwitchStatementNode`, `ESTreeIRGen-stmt.cpp:1273-1373`):**
  - Check whether all non-default case tests are constant `NumericLiteral`
    uint32 values (keyed by dispatch `uint32_t` value so `-0` and `+0` map to
    `0` per JS `===`!) or all `StringLiteral`. Deduplicate duplicate literal
    case keys keeping the **first** matching case's target label while still
    emitting **every** case body in source order for fall-through (`RuntimeModule.cpp:500-513`).
  - Select `UIntSwitchImm` when `uniqueCases >= 10 && range / uniqueCases <= 5`,
    or `StringSwitchImm` when `uniqueCases >= 10` (incrementing
    `bm.addStringSwitchImmInstr()`), recording `{instLoc, defaultLabel,
    uniqueCaseLabels}` for post-concatenation jump-table emission.
  - Otherwise, emit an inline chain of `JStrictEqualLong` tests against each
    case expression (preserving exact JS evaluation order) followed by `JmpLong`
    to default/after-switch. **Discriminator snapshot rule:** if
    `discriminant` evaluates to a mutable `LocalReg` (anything other than an
    owned temp or immutable constant), copy it into a dedicated temp register
    `discrTemp` **before** evaluating any `case` test expression, so
    `switch (x) { case (x = 2): ... }` compares the snapshotted initial value.
- **Exception handlers (`try`/`catch`/`finally` and `for-of` / destructuring
  iterator close, `ESTreeIRGen-except.cpp:15-143`, `BCProvider.cpp:332-343`):**
  - Maintain a `SurroundingTry` stack. Each `SurroundingTry` saves:
    - `SurroundingTry *outer` and `uint32_t depth` (0 = outermost)
    - `savedLexScope`, `savedDirectScopeID`, `savedEnvReg`, `savedEnvIdx`
      (the lexical & debug environment state enclosing the `try`)
    - `uint32_t curRangeStart` (start offset of currently open protected span)
    - `Label catchLabel`
    - `SmallVector<std::pair<uint32_t, uint32_t>, 2> ranges`
    - `std::function<void(ControlFlowChange, Label *)> genFinalizer`
  - **Abrupt exit (`break`, `continue`, `return`) inside nested `try` blocks:**
    1. For `return expr`, evaluate `expr` into a temp reg BEFORE closing any
       range or running any finalizer (still inside `sourceTry`!).
    2. Collect `exited = [try_0, try_1, ..., try_k]` walking from `sourceTry`
       up to (excluding) `targetTry`, and save the current `{curLexScope,
       curDirectScopeID, curEnvReg, curEnvIdx}`.
    3. Loop `i = 0 .. k` sequentially (matching `ESTreeIRGen-except.cpp:107-141`):
       - Close **only `try_i`'s** open span (`if (curLoc > try_i->curRangeStart)
         try_i->ranges.push_back({try_i->curRangeStart, curLoc})`) **immediately
         before** running `try_i`'s finalizer. *(Critical: `try_{i+1}..try_k`
         REMAIN OPEN while `try_i`'s finalizer runs so an exception thrown by
         an inner `finally` is caught by an enclosing outer `try/catch`!)*
       - Set `surroundingTry = try_i->outer` and restore `{curLexScope,
         curDirectScopeID, curEnvReg, curEnvIdx} = try_i->saved*` (emitting a
         debug source record under `ALL`).
       - Invoke `try_i->genFinalizer(...)`. If `genFinalizer` itself executes
         an abrupt `return`, `break`, or `continue`, that unwinds recursively
         from `try_i->outer` using the same save/restore discipline and
         naturally supersedes the outer pending transfer. By contrast, a
         `throw expr` inside `genFinalizer` simply emits `Throw` while
         `surroundingTry == try_i->outer` (and outer handlers `try_{i+1}..try_k`
         remain open), so any enclosing `catch` or outer `finally` intercepts
         it directly (`ESTreeIRGen-stmt.cpp:175`).
    4. Emit the transfer (`JmpLong` / `Ret`).
    5. Restore `surroundingTry = sourceTry` and `{curLexScope, curDirectScopeID,
       curEnvReg, curEnvIdx}`, and **reopen `try_i->curRangeStart = curLoc` on
       EVERY `try_i` in `exited`** so subsequent reachable code inside the
       innermost `try` remains covered by all enclosing handlers!
  - On normal exit from the `try` body: close the final span, restore saved
    lexical/env state, emit `finally` (if any), `JmpLong` to `afterTry`, then
    bind `catchLabel` and emit `Catch` + catch body (or `Catch r_ex` +
    `finally` + `Throw r_ex`).
  - At function end, collect all `{start + P, end + P, catchLabel.offset + P, depth}`
    entries and sort by **descending `depth`** (inner handlers first, matching
    `Exceptions.cpp:203-205` and `BCProvider.cpp:336-341` first-match scan).

### Targeted single-pass AST peepholes (backed by Octane data)

Each is a ~10–40 line local check in `genBinaryExpr` / `genCallExpr` /
`genIfStatement` with zero IR or dataflow analysis:
1. **`x | 0` / `0 | x` → `ToInt32`** and **`x >>> 0` → `ToUint32`**
   (`BytecodeList.def:806-809`, big win on `zlib` / `mandreel` / `gbemu`).
2. **Literal constant folding** for unary/binary ops on `NumericLiteral` /
   `BooleanLiteral` / `StringLiteral` (e.g., `-1`, `1 << 8`, `0x100 | 0x20`,
   `"a" + "b"` — avoids runtime ops and extra constant registers).
3. **Constant-condition branch elimination** (`if (0)`, `if (true)`, `while (0)`):
   emit only the live branch (big win on `zlib`'s emscripten CFG).
4. **Property index shortcut:** `obj[k]` where `k` is a `NumericLiteral`
   representable as `uint8_t` emits `GetByIndex dst, obj, k`
   (`BytecodeList.def:462`).
5. **Syntactic `fn.call(...)` / `fn.apply(thisArg, arguments)` fast path
   (Phase 2, optional):** Emit `JmpBuiltinIs` + direct `Call*` /
   `CallBuiltin HermesBuiltin_applyArguments` (mirroring
   `LowerBuiltinCalls.cpp:244-340`), which alone recovers 100% of `raytrace`'s
   remaining 850 ms gap; similarly `Math.imul(a, b)` → `Imul` when
   `staticBuiltins` is enabled (`LowerBuiltinCalls.cpp:209-242`).

---

## Optional debugging support (`DebugInfoSetting`)

Direct AST-to-HBC supports all four `DebugInfoSetting` levels (`Context.h:91-106`,
`CompilerDriver.cpp:389-415,1316-1324`) natively, with zero IR allocation:

| `DebugInfoSetting` | Trigger | Locals storage | `DebugSourceLocation` emitted for | `statement` | `envIdx` (`DebugScopingInfo`) | `AsyncBreakCheck` | `DirectFunctionMeta` persisted |
|---|---|---|---|---|---|---|---|
| `NONE` | `-g0` | Registers (unless captured) | None | 0 | 0 | Only if `emitAsyncBreakCheck` | Only if lazy |
| `THROWING` | `-g1` (default) | Registers (unless captured) | Throwing instructions only | 0 | 0 | Only if `emitAsyncBreakCheck` | Only if lazy |
| `SOURCE_MAP` | `-g` / `-g2` / `-g3` | Registers (unless captured) | Every instruction with valid `SMLoc` | 1-based | 0 | Only if `emitAsyncBreakCheck` | Only if lazy |
| `ALL` | CLI `-Xg3`; API `CompileFlags::debug = true` (`hdb`, `DebuggerTest`) | **All listable decls in heap `Environment`** | Every instruction with valid `SMLoc` | 1-based | **Active `DebugScopingInfo::forRegister(envReg, lexScopeIdx, directScopeID)`** | **Function entry (after `Create*Environment`) + every backward jump** | **Always (`CompiledEval` or `Lazy`)** |

### Exact invariants for `DebugInfoSetting::ALL`

1. **Statement numbering (`DebugInfo.h:126-129`, `ESTreeIRGen-stmt.cpp:32,244,519-565`,
   `test/debugger/step-for.js:16`):**
   - Increment `statementCount_` (starting at `0`, first statement = `1`) at the
     top of `genStatement` AND for each `VariableDeclaratorNode` inside a
     `VariableDeclarationNode` (`let a = f(), b = g()` steps declarator by
     declarator, `ESTreeIRGen-stmt.cpp:244`).
   - For `for (init; test; update) body`: carry the initializer's final
     `statementCount_` directly into `test` and `update` (so `init` → first
     `test` has no extra stop before the first body visit, and `test`/`update`
     share that header statement ID distinct from the body's `statementCount_`
     increment), matching `ESTreeIRGen-stmt.cpp:519-565` and
     `test/debugger/step-for.js:16` (one header stop between body visits).
   - Record `statement = statementCount_` on every emitted `DebugSourceLocation`.
2. **Environment dominance, entry-state records, & `envIdx`
   (`Debugger.cpp:1115-1154`, `Interpreter.cpp:1250-1257,1988,3435`,
   `DebugInfo.cpp:246-279`):**
   - Every `DebugSourceLocation` describes the live environment **on entry** to
     that PC.
   - Reserve `envIdx = 0` strictly for PCs before the function's root
     `Environment` is stored (i.e., `constPrologue_` `[0, P)`, the root
     `Create*Environment`, and its wide-mode `MovLong r_env, r_scratch`).
   - Immediately **after** storing `r_env`, activate:
     `curEnvIdx_ = stageScopingInfo(DebugScopingInfo::forRegister(r_env, curLexScope->idxInParentFunction, curDirectScopeID))`
     and emit a valid `DebugSourceLocation` at the very next instruction.
   - While emitting an **inner** `CreateEnvironment` (and its wide-mode
     `MovLong r_innerEnv, r_scratch`), keep `curEnvIdx_` pointing to the
     already-live **outer** `Environment` (never `0`), switching `curEnvIdx_`
     to the inner `DirectScopeID` only immediately after `r_innerEnv` holds the
     new `Environment`.
   - When entering/exiting any inner `LexicalScope` (`BlockStatement`,
     `CatchClause`, `ForStatement`), push/pop `{curLexScope, curDirectScopeID,
     curEnvReg, curEnvIdx}` and emit an explicit `DebugSourceLocation` record
     immediately on transition so the previous `envIdx` never leaks across
     unannotated PCs.
   - **Mandatory valid-location records (never a `line = 0` gap):** Because a
     `line = 0` gap does not encode `envIdx` (`DebugInfo.cpp:250`), emit a
     valid `DebugSourceLocation` carrying the current live `envIdx` at every
     pause-capable or throwing PC:
     - branch targets, `Catch` entry (before catch-param binding),
       `AsyncBreakCheck`, and **`Ret`** (including synthesized implicit
       `return undefined` epilogues, since `Interpreter.cpp:1405` checks async
       break requests on `Ret`!);
     - every JS-reentrant instruction (`Call*` including calls in parameter
       default initializers, `Construct*`, property get/set/delete/`in`/
       `instanceof`, coercions/operators invoking `valueOf`/`toString`);
     - every non-reentrant or synthesized throwing instruction (`Throw`,
       `ThrowIfEmpty`, `ThrowIfHasRestrictedGlobalProperty`,
       `CallBuiltin HermesBuiltin_throwTypeError`, `LoadConstBigInt*`,
       `CreateRegExp`, etc. — pause-on-throw at `Interpreter.cpp:3435`).
   - Because AST emission emits `Create*Environment` strictly before visiting
     any child inside that scope, `r_env` **always** dominates every instruction
     carrying its `envIdx` — completely eliminating `FixupEnvIDVisitor`
     (`BytecodeGenerator.cpp:485-633`).
   - **Wide-mode compatibility:** `DebugScopingInfo::forRegister` stores a
     `uint32_t` (`DebugInfo.h:61-64`), and `Debugger::getEnvironmentForScopingInfo`
     indexes `frameRegs[scopingInfo.getRegister()]` directly in C++
     (`Debugger.cpp:1146-1147`), so `r_env >= 256` works without restriction
     once `MovLong r_env, r_scratch` completes before activating `curEnvIdx_`.
3. **`AsyncBreakCheck` placement (`ISel.cpp:2582-2590,2661-2669`):**
   - Emit `AsyncBreakCheck` once at function body entry **after** root
     `Create*Environment` (and its wide-mode store, plus its debug record) so
     `r_env` already holds a valid `Environment*` if the debugger pauses on
     entry.
   - Emit `AsyncBreakCheck` immediately before every backward jump (loop
     back-edge).
4. **Staged source locations, gap records, & per-module `FileAndSourceMapIdCache`
   (`ISel.cpp:532-596,616-644`, `DebugInfo.cpp:203-292`):**
   - Each `BytecodeModule` owns its own `FileAndSourceMapIdCache` (on
     `BCProviderFromSrc::CompilationData`; fresh per `eval` module — never
     shared across different `BytecodeModule`s).
   - During a batch, per-function source locations (`SMLoc`, `statement`,
     `DebugScopingInfo`, shifted `address + P`) are staged inside
     `DirectBatchTransaction` without mutating `DebugInfoGenerator` or
     `FileAndSourceMapIdCache`.
   - At batch commit only: intern filenames/sourceMappingURLs via
     `obtainFileAndSourceMapId` (honoring `stripSourceMappingURL` and magic
     URLs), intern `DebugScopingInfo` entries (deduplicated by both
     `lexicalScopeIdxInParentFunction` and `directScopeID`), emit `line = 0`
     invalid-location gap records on non-pause located→unlocated transitions
     (`ISel.cpp:630-634`), deduplicate repeated addresses
     (`BytecodeGenerator.cpp:72-85`), call `appendSourceLocations`, patch each
     `BytecodeFunction`'s debug offset, and finalize via
     `std::move(debugInfoGen).generate()` to flush
     `UniquingFilenameTable::appendFilenamesToStorage()`.
5. **Variable inspection & end-to-end `DirectScopeID` plumbing
   (`CodeBlock.cpp:299`, `eval.cpp:76`, `HBC.cpp:544-675`):**
   - Plumb `DirectScopeID` alongside `lexicalScopeIdxInParentFunction` from
     `DebugScopingInfo` through `CodeBlock::getVariableCounts`,
     `CodeBlock::getVariableInfoAtDepth`, `Debugger::evalInFrame` →
     `evalInEnvironment` (`eval.cpp:76`) → `hbc::compileEvalModule` →
     `generateBytecodeModuleForEvalDirect` (defaulting to
     `kInvalidDirectScopeID` for legacy IR functions).
   - Update `getFunctionInfo` (`HBC.cpp:546-562`) to read
     `bcFunc.getDirectMeta()->semInfo` when `directMeta_` is present (falling
     back to `getFunctionIR()` for IR-compiled functions).
   - Update `getVariableCounts` / `getVariableInfoAtDepth` (`HBC.cpp:564-675`):
     - **Lexical visibility first (both Direct and bridged IR):** ALWAYS walk
       the `sema::LexicalScope` chain starting from `beginLexScope` (matching
       `HBC.cpp:564-640`) to determine which declarations are visible at each
       debugger `scopeDepth` — preserving exact block-scope visibility when
       multiple lexical scopes share one physical `Environment`!
     - **Physical slot lookup second:**
       - For a Direct function (`directMeta_` present), start from
         `beginDirectScopeID` and find the owning physical `ScopeEntry` for the
         visible `decl` along `ScopeEntry::parentID` across `DirectScopeTable`
         (never reading shared `LexicalScope::customData`), yielding:
         ```cpp
         uint32_t varScopeDepth = beginEntry.envDepth - targetEntry.envDepth;
         uint32_t slot = targetTable.declSlots.lookup({targetEntry.id, decl});
         return {decl->name.str(), varScopeDepth, slot};
         ```
       - For an IR-fallback function nested inside Direct ancestors, once the
         lexical walk reaches a Direct ancestor `LexicalScope`, resolve `decl`
         through the bridged `VariableScope` parent chain attached to the IR
         function's `FunctionScope` (each bridged `VariableScope` records its
         source `(DirectScopeTable *, DirectScopeID)`, so slot lookup reads
         `DirectScopeTable::declSlots` for that exact physical scope without
         colliding on shared `LexicalScope::customData` or losing lexical
         visibility!).
6. **Lazy breakpoints (`HBC.cpp:421-498`):**
   - `findSMLocFromCoords` and `findSMRangeForLine` read
     `provider->getGlobalSourceRange()` and
     `Context &ctx = provider->getASTContext() ? *provider->getASTContext()
     : provider->getModule()->getContext()` (also populating `astContext` from
     `M->shareContext()` when creating legacy IR providers so both Direct and
     legacy IR providers work cleanly!).
   - `coordsInLazyFunction` reads `lazyFunc.getDirectMeta()->sourceRange` when
     `directMeta_` is present (falling back to `F->getSourceRange()` for IR
     lazy functions).
7. **Debugger local `eval` (`HBC.cpp:254-392`, `Debugger.cpp:1316-1369`,
   `ESTreeIRGen.cpp:226-286`, `ESTreeIRGen-func.cpp:1558-1588`):**
   - **Persisting `CompiledEval` captured state (`ESTreeIRGen-func.cpp:1558-1587`):**
     When saving `DirectFunctionMeta` for `Kind::CompiledEval`, persist
     `capturedState.thisSlot` and `capturedState.newTargetSlot` **ONLY** when
     `isArrow || isNestedInDerivedCons` (i.e., `semCtx.nearestNonArrow(semInfo)->constructorKind == Derived`,
     matching `ESTreeIRGen-func.cpp:1563-1567` verbatim!). For an ordinary
     non-arrow function or base class constructor (even if it allocated a `this`
     or `new.target` env slot for child arrows), leave `CompiledEval`'s
     `capturedState.thisSlot` and `newTargetSlot` **invalid** so debugger
     `eval` paused in that function uses its own incoming frame's `this` and
     `new.target`! *(This matches IRGen's existing debugger parity: `Debugger::evalInFrame`
     passes `undefined` as incoming `new.target` for every `JSClass` frame,
     including base constructors, and forwards the original receiver argument,
     `Debugger.cpp:1333`.)*
   - In `compileEvalWorker`: if `enclosingFunc.getDirectMeta()` is present:
     - Read `Context &context = *provider->getASTContext()`,
       `DirectFunctionMeta &meta = *enclosingFunc.getDirectMeta()`, and the
       exact stopped `(lexScopeIdx, stoppedDirectScopeID)` plumbed from the
       paused frame's `DebugScopingInfo`.
     - Parse & resolve `eval` source with `SemanticResolver::runInScope` into a
       child `SemContext`, passing `meta.hasSuperBinding` (`homeObjectSlot.isValid()`,
       `HBC.cpp:347-355`).
     - Receiver / `new.target` / arrow-shape parity:
       - If `meta.capturedState.thisSlot.isValid()` (true ONLY for arrow
         functions and class constructors per the rule above), compile the eval
         `ProgramNode` as arrow-shaped, reading `this` from
         `capturedState.thisSlot` (preserving the derived-constructor TDZ
         guard before `super()`) and `new.target` from `capturedState.newTargetSlot`.
       - Otherwise (ordinary function frame), read `this` and `new.target` from
         the eval function's incoming frame (`LoadParam 0`/`LoadThisNS`,
         `GetNewTarget`), which `Debugger::evalInFrame` populates from the
         stopped frame (`Debugger.cpp:1333-1354`).
       - Propagate `homeObjectSlot`, `clsConstructorSlot`, and
         `clsInstElemInitSlot` into the eval context.
     - If the eval `ProgramNode` itself can be Direct-compiled: compile via
       `generateBytecodeModuleForEvalDirect` with `incomingEnvDepth =
       stoppedEntry.envDepth`, `stoppedDirectScopeID = stoppedEntry.id`, and
       wrap the resulting `BytecodeModule` in a new `BCProviderFromSrc` sharing
       `astContext` and the child `SemContext` (with its own fresh
       `FileAndSourceMapIdCache`).
     - If the eval root `ProgramNode` requires IR fallback (e.g., contains a
       generator or Phase-1 class): create a **fresh** `std::shared_ptr<Module>
       evalMod` stored on the eval `BCProviderFromSrc::compilationData_.M`,
       create a dummy top-level IR `Function` inside `evalMod` (matching
       `ESTreeIRGen.cpp:226`), build the ancestor bridge `VariableScope` chain
       for `stoppedEntry` AND its destination-local `(LexicalScope* ->
       VariableScope*, Decl* -> Variable*/GlobalObjectProperty*)` lookup table
       directly **inside `evalMod`** (zero cross-module IR pointers and zero
       mutation of shared parent `customData`!), construct a stub
       `EvalCompilationDataInst` in `evalMod` pointing to that `evalMod` bridge
       `VariableScope*`, and call `generateEvalIR` (using `evalMod`'s local
       bridge lookup) + `generateBytecodeModuleForEval`. `evalMod` remains
       owned by the eval `BCProviderFromSrc` for any later lazy compilation
       inside that eval!

---

## Per-function IR fallback and captured-scope bridge

### When a function falls back to IR

Direct AST-to-HBC falls back to the existing IR pipeline (`ESTreeIRGen` →
`lowerModuleIR` → `HVMRegisterAllocator` → `HBCISel`):
- **Whole-program fallback:** When the initial `ProgramNode` itself has
  `hasDirectBCUnsupported` (e.g., a top-level Phase-1 ES6 `class`) or
  compilation is in `-typed` mode, bypass `DirectBCGen` completely for that
  module and invoke `generateIRFromESTree` + `generateBytecodeModule` directly.
- **Per-function fallback (nested function + all lexically nested descendants):**
  When a nested function is a generator (`function*`), `async` function, or
  (in Phase 1 only) contains an ES6 `ClassDeclaration` / `ClassExpression` /
  `super` / `PrivateName`. Once a function `G` falls back to IR, `G` and **all
  functions lexically nested inside `G`** are compiled by the IR pipeline —
  DirectBCGen is never re-entered beneath an IR fallback function, so no
  reverse IR → Direct scope bridge is ever needed.

### Batch transaction, rollback, and mixing Direct and IR in one `BytecodeModule`

Every eager and lazy compilation batch executes inside a
**`DirectBatchTransaction`** so neither wide-mode retry nor lazy batch failure
can ever leave partial functions, holes, double-destroyed IR, or leaked debug /
function-source entries:

1. **Snapshot & staging (`DirectBatchTransaction`):**
   - Records `numFuncsBefore = bm.getNumFunctions()`.
   - Stages ALL newly generated `BytecodeFunction`s (both Direct and fallback),
     the lazy root replacement `std::unique_ptr<BytecodeFunction>` (for
     `lazyFuncID`), ALL `{funcID, strID}` `FunctionSourceTable` entries, and
     ALL per-function raw debug records (`SMLoc`, `statement`,
     `DebugScopingInfo`, `address + P`) in transaction-local buffers. Nothing
     is written into `bm.functions_` (beyond reserving slots via `addFunction`),
     `bm.functionSources_`, `DebugInfoGenerator`, or `FileAndSourceMapIdCache`
     until every function in the batch succeeds.
   - Tracks `llvh::SmallVector<Function *, 8> batchFallbackIRFuncs`: the exact
     IR `Function*`s created in `fallbackModule` by **this** batch.
   - **Single cleanup owner for staged IR:** Fallback `BytecodeFunction`s are
     staged with their `Function*` pointer **detached** (ownership stays solely
     with `tx.batchFallbackIRFuncs` until commit; on commit, ownership transfers
     into the committed `BytecodeFunction` as usual at `Bytecode.cpp:65`). On
     rollback, discarding staged `BytecodeFunction`s touches zero IR, and
     `tx.batchFallbackIRFuncs` erases each unpublished `Function*` exactly once
     (zero double-destroy!).
2. **Mixed-batch fallback entry points (`ESTreeIRGen` + `BytecodeModuleGenerator`):**
   - `ESTreeIRGen::doDirectFallbackFunction(...)`: lazily ensures a dummy
     top-level IR `Function` exists on `fallbackModule` (never emitted to HBC),
     runs `emitLazyGlobalDeclarations` (`ESTreeIRGen-func.cpp:1027-1042`) for
     declared globals, enters a dummy top-level `FunctionContext`, seeds the
     exact bridged `parentVarScope` + `CapturedState` for the enclosing
     `DirectScopeID`, compiles the fallback `FunctionLikeNode` + nested
     children via `drainCompilationQueue()`, records `{rootIRFunc,
     reservedFuncID}` in `tx.reservedFallbackFuncIDs`, and appends every newly
     created IR `Function*` into `tx.batchFallbackIRFuncs`.
   - `BytecodeModuleGenerator::generateFallbackFunctions(tx.reservedFallbackFuncIDs, tx.batchFallbackIRFuncs, tx)`:
     supports **any number of fallback roots in one batch** via the explicit
     `llvh::DenseMap<Function *, uint32_t> reservedFallbackFuncIDs` map.
     Compiles **only** functions in `tx.batchFallbackIRFuncs` plus any
     additional IR functions added to `fallbackModule` during lowering
     (discovered by diffing `fallbackModule`'s function set before/after
     lowering and adding them to `tx.batchFallbackIRFuncs` with fresh IDs from
     `bm.addFunction()`!), never scanning unrelated functions in
     `fallbackModule` and NOT requiring `bm.getBCProviderFromSrc()` to be set
     yet (works in both eager and lazy batches!). Uses
     `StringLiteralTable::OptimizeMode::None` (`preserveStringIDs = true` on
     `BytecodeGenerationOptions`) so existing string IDs embedded in Direct
     bytecode are never remapped, appends literals via
     `initializeSerializedLiteralsLazy`, and stages the resulting detached
     `BytecodeFunction`s, `FunctionSourceTable` entries, and debug data into
     `tx` (never calling `bm.setFunction(lazyFuncID, ...)` before commit and
     leaving `bm.globalFunctionIndex_` untouched!).
   - **Mixed-module lazy IR routing (`HBC.cpp:194-206`):** When
     `compileLazyFunctionWorker` compiles a lazy stub carrying `functionIR_`
     inside a mixed Direct+IR `BytecodeModule` (`bm.isDirectMode() == true`,
     e.g., a lazy child inside an IR-fallback function), start
     `DirectBatchTransaction` **before** calling `generateLazyFunctionIR` and
     enroll **every** IR `Function*` created by `generateLazyFunctionIR` (both
     the root AND every eager or lazy nested child created while
     `drainCompilationQueue()` runs, `ESTreeIRGen.cpp:408`) into
     `tx.batchFallbackIRFuncs` **as IRGen creates them** (before `HBC.cpp:196`'s
     diagnostic check!). Thus if `generateLazyFunctionIR` fails with
     diagnostics and returns early before `generateFallbackFunctions`, rollback
     erases every newly created IR function (including unpublished lazy child IR
     functions that `resetForMoreCompilation()` would otherwise preserve,
     `IR.cpp:946`!) and calls `fallbackModule->resetForMoreCompilation()`. When
     IRGen succeeds, route backend generation through `generateFallbackFunctions`
     under that same transaction so string IDs, staged debug/source tables, and
     `truncateFunctions` rollback remain uniform across the entire module.
3. **Commit (all functions in batch succeeded):**
   - Transfer staged `BytecodeFunction`s (and IR ownership for fallback ones)
     into `bm`, installing the lazy root replacement at `lazyFuncID` **last**.
   - Merge staged `FunctionSourceTable` entries into `bm.functionSources_` in
     strict ascending `funcID` order with **at most one entry per `funcID`**
     (replacing any prior entry for `lazyFuncID`, preserving `CodeBlock.cpp:319`
     `std::lower_bound`).
   - Intern staged filenames and `DebugScopingInfo` records into
     `DebugInfoGenerator` using `CompilationData::fileAndSourceMapIdCache`,
     call `appendSourceLocations`, patch each staged `BytecodeFunction`'s debug
     offset, and finalize filenames via `std::move(debugInfoGen).generate()`.
   - Flush newly added strings with `populateStorage(OptimizeMode::None)` +
     `appendStringMetadataFromStringTable(startIdx)`, call
     `if (auto *p = bm.getBCProviderFromSrc()) p->setBytecodeModuleRefs();`
     (non-null on lazy batches; null on eager batches where the provider is
     constructed afterward), and call
     `if (fallbackModule) fallbackModule->resetForMoreCompilation();`.
4. **Rollback (any compile/encoding error in batch):**
   - Discard `tx`'s staged `BytecodeFunction`s, staged `FunctionSourceTable`
     entries, and staged debug records (`DebugInfoGenerator`,
     `FileAndSourceMapIdCache`, `bm.functionSources_`, and `bm.getFunction(lazyFuncID)`
     remain completely unpolluted — zero leaked breakpoint locations or source
     entries for reusable function IDs!).
   - Truncate `bm.functions_` back to `numFuncsBefore` via
     `bm.truncateFunctions(numFuncsBefore)` (replacing `popUncompiledFunctions()`,
     which only pops trailing nulls and would fail if a grandchild completed
     before a sibling failed!).
   - If `fallbackModule` exists: erase every `Function*` in
     `tx.batchFallbackIRFuncs` from `fallbackModule` and call
     `fallbackModule->resetForMoreCompilation()`.
   - Flush any strings appended to `StringLiteralTable` (`OptimizeMode::None` +
     `appendStringMetadataFromStringTable`) and call
     `if (auto *p = bm.getBCProviderFromSrc()) p->setBytecodeModuleRefs();` so
     borrowed `ArrayRef` views remain valid on lazy failure
     (`BytecodeGenerator.cpp:881`).
   - Let `compileLazyFunction()` cache the compile error on the untouched lazy
     stub at `lazyFuncID` once (`HBC.cpp:414-418`).
5. **Captured-scope bridge (outer Direct function → inner IR fallback function):**
   - Before invoking `ESTreeIRGen::doDirectFallbackFunction` for fallback
     function `G` enclosed by `DirectScopeID S`:
     - Lazily materialize a chain of stub IR `VariableScope`s in destination
       module `destMod` (`fallbackModule` for mixed functions, or fresh
       `evalMod` for eval-root fallback) for `S` and its `parentID` ancestors
       (matching runtime parent chains — including sibling head vs. iteration
       envs for `for-in`/`for-of`!), stored in `destMod`'s own
       **destination-owned `DirectBridgeCache`** (`(DirectScopeTable *,
       DirectScopeID) -> VariableScope*`, per-`VariableScope` `Decl* -> Variable*`,
       and `GlobalObjectProperty*` map — never caching `evalMod*` pointers on
       an ancestor `DirectScopeTable`!). For `fallbackModule` entries, pin each
       scope via `varScope->setPinned()` and record `{destMod, {scopeID,
       varScope}}` in `ownedBridgeScopes`.
     - **Recovery on lazy compilation & debugger `eval` inside an IR-fallback
       function (`HBC.cpp:194,361`, `Instrs.h:6688`, `ESTreeIRGen.cpp:226`,
       `ESTreeIRGen.h:2087`):**
       - On **lazy compilation** inside an IR-fallback function:
         `LazyCompilationDataInst::getParentVarScope()` directly supplies
         `curParentVarScope`, whose ancestor chain reaches the exact bridged
         `VariableScope*`s in `destMod->directBridgeCache_`.
       - On **debugger `eval`** inside an IR-fallback function (`doItInScope()`,
         `ESTreeIRGen.cpp:226`, `HBC.cpp:290`): the stopped
         `sema::LexicalScope *stoppedLexScope` (obtained from the IR function's
         `semInfo->getScopes()[lexicalScopeIdxInParentFunction]`) belongs to the
         **IR-fallback function itself**, so its existing IR-owned
         `stoppedLexScope->customData` directly yields its physical
         `VariableScope *stoppedVarScope` (unchanged from `ESTreeIRGen.cpp:226`!).
         Seeding `curParentVarScope = stoppedVarScope` walks up through
         `EvalCompilationDataInst::getFuncVarScope()` directly into the bridged
         Direct ancestor `VariableScope*`s in `destMod->directBridgeCache_`.
       - Update `ESTreeIRGen::getDeclData(decl)` and `getScopeData(scope)` to
         check `Mod->lookupBridgedDecl(curParentVarScope, decl)` /
         `Mod->lookupBridgedScope(curParentVarScope, scope)` (walking
         `curParentVarScope`'s ancestor chain against `destMod->directBridgeCache_`)
         before falling back to `decl->customData` / `scope->customData`! Thus
         initial fallback, lazy compilation of children inside fallback, and
         debugger `eval` inside fallback ALL resolve the exact physical bindings
         without ever colliding on shared `customData`.
     - Populate each stub `VariableScope`'s `variables_` vector in exact
       physical slot order `0 .. envSize - 1` from `ScopeEntry::slotDecls`:
       visible user `Decl` variables at `[0 .. numVisibleSlots - 1]` and hidden
       / synthetic variables (`this`, `new.target`, `arguments`, `homeObject`,
       etc.) at `[numVisibleSlots .. envSize - 1]`.
     - For every bridged user `Variable`: set `setObeysTDZ(...)`,
       `setConstness(Decl::getKindConstness(decl->kind))`, and when TDZ applies
       set its IR type via the destination module's `TypeContext`:
       `M->getTypeContext().unionTy(Type::createAnyType(), Type::createEmpty())`
       (`TypeContext.h:964`, `ESTreeIRGen-func.cpp:894-904`).
     - Call `VariableScope::assignFixedSlotIndices(numVisibleSlots)` (asserting
       all visible vars precede hidden vars, setting `numVisibleVariables_ =
       numVisibleSlots`, and setting `indexInVariableList = i` directly so
       `VariableScope::assignIndexToVariables()` early-returns at `IR.cpp:656`
       and never reorders slots!).
     - Mark each bridged `VariableScope` with `isBridgedFromDirect_ = true` so
       `HBC.cpp::getVariableInfoAtDepth` reads its `variables_` directly without
       colliding on shared `LexicalScope::customData`.
     - Populate `GlobalObjectProperty*` for declared globals, seed `ESTreeIRGen`'s
       `Decl* -> Variable*` and `LexicalScope* -> VariableScope*` lookup from
       the exact `DirectScopeID` chain (so `for (let)` outer vs. body copies
       resolve to the exact physical binding live at `G`'s lexical site!), and
       pass the bridged `CapturedState` (`this`, `new.target`, `arguments`,
       `homeObject`, class slots).
     - **Phase 2 note:** When ES6 classes move into `DirectBCGen` in Phase 2,
       the bridge must also populate `PrivateNameFunctionTable` entries
       (`ESTreeIRGen-expr.cpp:3305`) for any fallback function nested inside a
       Direct class; in Phase 1 all ES6 classes use IR fallback.

---

## Phased implementation plan

### Phase 0: Non-IR metadata & `Sema` capture bits (small, independently testable)
- Add `Decl::captured`, `LexicalScope::hasCapturedDecl`,
  `FunctionInfo::{hasLazyChildren, hasDirectBCUnsupported, usesThis,
  maxLoopDepth}` (saturated to `3` before narrowing to `uint8_t`) in
  `SemContext.h` / `SemanticResolver.cpp`.
- Add `StringLiteralTable::addStringAndGetID`, `BytecodeModule` incremental
  literal-append helpers, `truncateFunctions`, sorted `FunctionSourceTable`
  merge, per-site template ID map, `preserveStringIDs` on
  `BytecodeGenerationOptions`, `VariableScope::{pinned_, isBridgedFromDirect_,
  assignFixedSlotIndices}`, and `Module::unpinVariableScope`.
- Add `DirectMeta.h` (`DirectScopeTable`, `DirectFunctionMeta`,
  `DirectBatchTransaction`), `DebugScopingInfo::directScopeID_`,
  `BytecodeFunction::directMeta_`, `CompilationData::{astContext,
  globalSourceRange, fileAndSourceMapIdCache}`, `allowPersistent()` fix, and
  `SemContext::directScopeTable`.
- Update `HBC.cpp` (`compileLazyFunctionWorker`, `compileEvalWorker`,
  `findSMLocFromCoords`, `findSMRangeForLine`, `coordsInLazyFunction`,
  `getVariableCounts`, `getVariableInfoAtDepth`) to dispatch on `directMeta_`
  and bridged `VariableScope`s vs. `functionIR_`.
- Skip unconditional `SHA1` in `CompilerDriver.cpp` when `DumpTarget == Execute`.

### Phase 1: Core Direct AST-to-HBC + optional debugging + IR fallback
- Implement `lib/BCGen/HBC/DirectBCGen/` behind `-Od` and
  `CompileFlags::directBCGen`:
  - Function pre-pass, visible-prefix/hidden-suffix storage layout,
    `Create*Environment`, outer env lookup, `FunctionHeader` &
    `FunctionSourceTable` (`ShowSource`/`HideSource`/`Sensitive`).
  - Expression emitter (`ExprVal`, 3 register ownership classes, destination-driven
    `genExpr`, alias guard, `genCondBranch`, all unary/binary/logical/ternary/
    optional-chaining/member/assignment/update/call/new/object/array/regexp
    with named capture groups/bigint/tagged templates with per-site IDs &
    tag-before-substitutions order/spread/array & object destructuring with
    outside-try `IteratorBegin`/`IteratorNext`).
  - Statement emitter (`var`/`let`/`const`/3-state physical-binding TDZ lattice/
    `globalReturnReg`, Annex B promoted block functions, `if`, `while`,
    `do-while`, `for`, scoped `for (let)`, `for-in`/`for-of` with sibling
    head & iteration envs, `switch` with deduped `UIntSwitchImm`/`StringSwitchImm`
    & discriminator snapshot, `try`/`catch`/`finally` with sequential
    `SurroundingTry` range splitting and lexical/env save-restore, labels,
    `return`, `throw`, `debugger`).
  - Prepended non-allocating `constPrologue_` (`GetGlobalObject`, valid short
    `GetParentEnvironment`, numeric/primitive `LoadConst*` with `-0.0` preserved;
    NO `LoadConstString*`) with post-concatenation `updateTableOffset` before
    padding/tables and `+P` handler/debug shifting.
  - Wide-mode (`> 256` body regs) retry with 5 scratch regs (`r0..r4`),
    canonical short `r_args` (`r5`), complete per-opcode writable operand
    table, widened `uint64_t` `frameSize + CalleeExtraRegistersAtStart` check,
    and child `funcID` reuse.
  - Core AST peepholes (`x | 0` → `ToInt32`, `x >>> 0` → `ToUint32`, constant
    folding, Annex-B-safe constant-condition branch skipping, `GetByIndex`).
  - Full `DebugInfoSetting::{NONE, THROWING, SOURCE_MAP, ALL}` support
    (`statement` with per-declarator increments & shared `for` header ID,
    entry-state `DebugScopingInfo` on all pause-capable & throwing PCs,
    `AsyncBreakCheck`, lazy breakpoints, debugger `evalInFrame` including
    standalone `evalMod` fallback).
  - Transactional per-function IR fallback (`DirectBatchTransaction`) with
    captured-scope bridge (handles generators, `async`, and ES6 classes in
    Phase 1) plus whole-program fallback when `ProgramNode` has
    `hasDirectBCUnsupported`.
- Validate on all 10 Octane benchmarks (compile + execution), `check-hermes`,
  debugger tests (`-DHERMES_ENABLE_DEBUGGER=ON`), and JIT tests
  (`-DHERMESVM_ALLOW_JIT=2` on non-debug functions).

### Phase 2: Native ES6 classes + syntactic `.call`/`.apply` fast path
- Implement direct emission for `ClassDeclaration` / `ClassExpression`
  (`CreateBaseClass`, `CreateDerivedClass`, `NewObjectWithParent`,
  `CreateThisForSuper`, `ThrowIfThisInitialized`, `GetByIdWithReceiverLong`,
  `PutByValWithReceiver`, private fields/methods/brand checks, static blocks,
  field initializers, plus `PrivateNameFunctionTable` bridging for nested IR
  fallback functions) — removing classes from the IR fallback set.
- Add syntactic `JmpBuiltinIs` fast path for `fn.call(...)` and
  `fn.apply(thisVal, arguments)` (recovering `raytrace`'s full `-O` speed)
  and `Math.imul` → `Imul` under `staticBuiltins`.

### Phase 3: Explicit opt-in (`-Od`) & lazy pre-parse follow-up
- Direct AST-to-HBC is selected explicitly via `-Od` (defaulting to smart-lazy
  compilation under `-Od`, with `-eager`/`-lazy` overrides), while all CLI,
  `RuntimeConfig`, `CompileFlags`, and `hdb` defaults remain `false` (IR
  pipeline) until a future default-enablement decision.
- Follow-up: investigate speeding up `preParseBuffer` (currently 95 ms vs.
  109 ms full parse on Mandreel) or raising `preemptiveFileCompilationThreshold`
  when Direct AST-to-HBC makes eager compilation faster than `preParse + lazy`.

---

## Verification and test plan

Per `DESIGN-PRINCIPLES.md` rule 6, every test specifies its prerequisite,
observable, and the deliberate break/mutation it catches:

1. **Sema capture unit tests (`unittests/Sema/`):**
   - Verifies `decl->captured` is `false` for uncaptured locals/params and
     `true` when read/written from an inner function/arrow (including 2+
     levels deep), `hasLazyChildren` propagates to enclosing functions,
     `usesThis` tracks `this`/`super`, and `maxLoopDepth` saturates at `3` even
     at 300 nested loops. *Catches:* missed cross-function capture, mis-marked
     sibling locals, or `uint8_t` wrap-around on deeply nested loops.
2. **Direct-bytecode lit tests (`test/BCGen/HBC/Direct/`):**
   - **No-env fast path & `-0.0` preservation:** `%FileCheck` disassembly
     verifies a leaf function emits zero `Create*Environment`/`LoadFromEnvironment`,
     caches `GetGlobalObject` once, fuses `a < b` into `JNotLessLong`, folds
     `x | 0` into `ToInt32`, never hoists `LoadConstString` into `[0, P)`, and
     returns `-Infinity` for `1 / x` when initialized from `-0.0` alongside
     `+0.0`. *Catches:* env materialization regression, string hoisting into
     prologue, or `+0.0`/`-0.0` `ConstKey`/ISel aliasing.
   - **Intermediate non-materializing function:** `A` (captures `x`) → `B`
     (no locals) → `C` (reads `x`). *Catches:* `B` passing `undefined` instead
     of `GetParentEnvironment 0` to `CreateClosure(C)`.
   - **Evaluation-order / alias safety & tagged templates:** `x = x + (x = 1)`,
     `f(x, x = 2)`, `switch (x) { case (x = 2): ... }` (initial `x = 1`),
     `` obj.tag`${obj = other}` ``, and `tag\`x\` === tag\`x\`` (`false`,
     while calling the same site twice in a loop returns `true`). *Catches:*
     missing mutable-local temp copy, missing switch discriminator snapshot,
     wrong tagged-template eval order, or raw-string cross-site dedup.
   - **Nested >4-arg calls & >255-arg plain calls:**
     `f(1, 2, 3, 4, g(10, 20, 30, 40, 50), 6)`, `new C(1, 2, 3, new D(4, 5, 6))`,
     and a plain call with 260 arguments verifying `new.target === undefined`
     in the callee. *Catches:* premature outgoing-arg `MovLong`, wrong reverse
     fixup indices, or garbage `newTarget` in `CallWithNewTargetLong`.
   - **Wide-mode (`> 256` body regs) operand-specific spill & canonical `r_args`:**
     Function with 280+ live locals exercising:
     (a) `for (let k in "ab")` where `%FileCheck` asserts the exact `GetPNameList`
     operand 2 backing register `N >= 256` has BOTH `MovLong rS, rN` before and
     `MovLong rN, rS` after, plus runtime assertion yielding `["0","1"]`;
     (b) array destructuring where `%FileCheck` asserts `IteratorBegin`'s
     write-only iterator result at `N >= 256` has `MovLong rN, rS` after with
     **no** prior reload;
     (c) `Call4` downgrade to `Call`;
     (d) a prototype getter on `Object.prototype[0]` that records
     `savedReceiver = this` and throws, invoked via `arguments[0]` in a wide
     function called with **0 explicit arguments** (`f()`), catching and
     asserting `arguments === savedReceiver`.
     *Catches:* missing `GetPNameList` op2 write-back, spurious write-only
     reload, >5 scratch overflow, or spilled `r_args` losing identity across a
     throwing getter. (Phase 2 adds a separate wide-mode `CreateDerivedClass`
     test.)
   - **Prepended prologue alignment (`P % 4 ∈ {1, 2, 3}`) with BOTH switch
     table types + thrown exception:** Three functions whose `constPrologue_`
     lengths `P` are asserted in `%FileCheck` disassembly to satisfy `P % 4 == 1`,
     `2`, and `3`, each containing **both** a 12-case `UIntSwitchImm` (with
     duplicate case keys verifying first-match + fall-through) AND a 12-case
     `StringSwitchImm`, plus a `try/catch` spanning an instruction that
     actually throws across the shifted handler boundary. *Catches:* calling
     `updateTableOffset` after appending tables, wrong `StringSwitchImm` base
     offset, or unshifted exception-handler boundaries.
   - **Nested `try`/`finally` sequential range closing & array destructuring
     cleanup:**
     (a) `try { try { return 1; } finally { throw 2; } } catch (e) { return e; }`
     returning `2`;
     (b) `try { if (c) return f(); g(); } finally { h(); }` verifying `g()`
     stays covered after the conditional return while exceptions in `h()` bypass
     the inner handler;
     (c) array destructuring whose `next()` throws (must NOT call `return()`),
     vs. whose target setter throws (MUST call `return()` and preserve the
     original exception even if `return()` also throws).
     *Catches:* closing outer try ranges before inner finalizers, failing to
     reopen all exited ranges, or wrapping `IteratorNext` inside the close try.
   - **Block-scoped loops, Annex B, RegExp named groups, & TDZ:**
     `while (n < 2) { let x = n++; fs.push(() => x); }`,
     `for (let [x = () => x] of rows) out.push(x)`,
     `for (let x = () => x; ...)` (RHS/head TDZ),
     `if (0) { function f() {} }` (Annex B outer binding remains `undefined`),
     named RegExp capture groups (including duplicate group names), and
     straight-line vs. conditional TDZ + `const` RHS-before-throw checks.
     *Catches:* flattening captured `while` blocks, missing `for-of` head/iter
     envs, hoisting Annex B stores out of dead branches, or false TDZ errors.
   - **Per-function IR fallback bridge & mixed lazy-failure rollback:**
     (a) Direct outer function `A` with synthetic `this` + captured `x`, `y`
     (including a `const` TDZ capture and a `for (let)` captured binding) and
     uncaptured `z`, enclosing an `async function` / `function*` `G` reading
     and mutating captures across `await`/`yield`, tested eagerly and under
     `-lazy`. *Catches:* `assignIndexToVariables` slot swap, missing TDZ/const
     metadata, or `BytecodeModuleGenerator` string ID remapping.
     (b) Lazy parent `P` (padded above `preemptiveFunctionCompilationThreshold`,
     `JSParserImpl.cpp:740`, so `P` is lazy) whose body succeeds and queues
     **two** small nested sibling children (each below the preemptive threshold
     so BOTH compile **eagerly** inside `P`'s lazy batch!): `C1` (an
     IR-fallback `async function` with `"show source"` that finishes IRGen +
     `generateFallbackFunctions` and stages its detached `BytecodeFunction`,
     `FunctionSourceTable`, and `DebugInfo` records into `tx`) followed by `C2`
     (a sibling whose body triggers a compile/TDZ error, failing the batch
     **after** `C1` has staged!). Verify `P` caches the error and no double-free
     occurs under ASan, then lazily compile a second lazy parent `P2` whose
     body introduces a newly discovered small eager child `C3` with distinct
     `"show source"` text (`BytecodeGenerator.cpp:819`), asserting `C3` claims
     `C1`'s exact rolled-back `funcID`, `C3.toString()` returns `C3`'s source,
     and breakpoints resolve to `C3`. *Catches:* function-table holes,
     double-destroyed fallback IR, or leaked `FunctionSourceTable` /
     `DebugInfo` entries.
3. **Debugger test suite (`-DHERMES_ENABLE_DEBUGGER=ON`, interpreter):**
   - Wire `CompileFlags::directBCGen` into `unittests/API/DebuggerTest.cpp`
     (`unittests/API/CMakeLists.txt:14-20`, via parameterized / dual-backend
     fixture) and `test/debugger/` (via `hdb -Od` flag) covering:
     - Eager & lazy breakpoint resolution (including after caller destroys
       input source buffer, `DebuggerTest.cpp:450-479`, and inside an `eval`
       script with its own `//# sourceURL`).
     - Statement stepping (`let a = f(), b = g()` per-declarator, `step-for.js`
       single header stop between body visits, pause-on-throw at `Throw` /
       `ThrowIfEmpty`).
     - Variable inspection across nested block scopes, `for (let)` header vs.
       body physical environments, closures, IR-fallback children nested under
       Direct parents, and `> 256`-register functions.
     - `evalInFrame` reading & mutating locals, outer captured vars, `this`,
       and `new.target` inside regular functions, arrow functions, derived
       constructors pre-/post-`super()`, and eval scripts that themselves fall
       back to IR (plus lazy functions inside such evals).
     *Catches:* uninitialized `envReg` at pause PCs, leaked `line = 0` gaps,
     wrong `FileAndSourceMapIdCache` across eval modules, `customData`
     collisions, or dangling eval bridge pointers after child `SemContext`
     destruction.
4. **Full VM, JIT, & benchmark matrix:**
   - `check-hermes` on ASan+Debug (`-O1`) with
     `-DHERMES_ENABLE_DEBUGGER=ON -DHERMES_MEMORY_INSTRUMENTATION=ON`
     (interpreter + full debugger suite, `-j16` for `hermes-lit`), PLUS a
     separate `-DHERMESVM_ALLOW_JIT=2` verification run executing Direct lit
     tests and hot-loop workloads explicitly with `-Od -Xjit=force`
     and `-Od -Xjit=on` (`RuntimeFlags.h:213-228`, `hermes.cpp:110-118`,
     without `-Xg3` / `AsyncBreakCheck`), confirming hot loops actually
     JIT-compile (via JIT stats/dump) with saturated `LoopDepth`.
   - Release build benchmark verification across all 10 Octane benchmarks:
     1. Exact output parity with `-O` (for `zlib.js`, pin `Date.now` and verify
        a deterministic checksum over the decompressed output bytes rather than
        Octane's silent harness).
     2. Eager compile time `>= 10×` faster than `-O` AND `>= 4×` faster than
        `-O0 -eager` on Mandreel/TypeScript/PDF.js/zlib.
     3. Lazy compile time `>= 8×` faster on Mandreel's 146 lazy functions.
     4. Pure `.hbc` execution geomean within `1.15×` of `-O` (non-debug mode).

---

## Risks and adversarial edge cases

1. **Maintenance surface (duplicating untyped `ESTreeIRGen` semantics):**
   Direct AST-to-HBC duplicates ~3–4K LOC of untyped JS lowering. Mitigation:
   keep `DirectBCGen` strictly untyped JS (never Flow typed mode), share
   `SemanticResolver` and `SerializedLiteralGenerator` / `DebugInfoGenerator` /
   `BytecodeInstructionGenerator`, and keep generators/`async` on the IR
   fallback permanently unless profiling shows a workload dominated by compiling
   huge generators.
2. **Code size growth from unshrunk forward `*Long` jumps:** Each forward
   jump is 3 bytes wider than its short `Addr8` variant. For direct
   run-from-source execution, memory overhead is ~5–10% of bytecode size
   (well under 500 KB on Mandreel's 4.8 MB source) in exchange for eliminating
   O(N²) `vector::erase` in `ISel::resolveRelocations`. Backward jumps still
   emit short `Addr8` directly.
3. **String IDs `>= 256` without frequency reordering:** Without `sortAndRemap`,
   hot property names encountered after the first 256 identifiers emit
   `GetById` (1 byte wider than `GetByIdShort`) instead of `GetByIdShort`.
   In the interpreter both hit the exact same property inline cache; impact on
   execution speed is negligible.
4. **Prologue constant cache hurting cold one-shot functions:** A huge
   straight-line initializer (like Mandreel's top-level array setup) that uses
   thousands of distinct constants once would waste prologue time if every
   constant were cached. Caching only `GetGlobalObject`, valid short
   `GetParentEnvironment`, `{undefined, 0, 1, true, false, null}`, numeric
   constants first seen inside a loop (`curLoopDepth > 0`), and numeric
   constants seen at least twice (never strings)—capped at `nextReg < 160`—
   prevents prologue bloat and avoids pushing functions over the 256-register
   cliff.
5. **Debug-mode compile speed & memory:** Under `DebugInfoSetting::ALL`,
   `DirectBCGen` materializes `Environment`s for all locals (required by
   `Debugger::getVariableInFrame` reading `env->slot(...)`), so debug-mode
   execution runs at `-O0`-like local-access speed (same as today's `-Xg3` /
   `CompileFlags::debug`), while **compile speed still gets the full 10–30×
   speedup** because IR, lowering, `RegAlloc`, `FixupEnvIDVisitor`, and `ISel`
   are all bypassed.
6. **Exception inside `evalInFrame` or lazy compile failure:** All eager and
   lazy batches execute inside `DirectBatchTransaction`, which stages every
   `BytecodeFunction`, `FunctionSourceTable` entry, and `DebugInfo` record
   until the entire batch succeeds. On any SyntaxError, TDZ error, or encoding
   error mid-batch, rollback discards all staged records, truncates
   `bm.functions_` back to `numFuncsBefore`, erases unpublished fallback IR
   functions once through their sole owner `tx.batchFallbackIRFuncs`, clears
   `semCtx_.clearPromotedDecls()`, flushes any appended strings and refreshes
   `setBytecodeModuleRefs()` (when a provider is attached on lazy batches) so
   borrowed views stay valid (`BytecodeGenerator.cpp:881`), and lets
   `compileLazyFunction()` cache the error once on the untouched lazy stub
   (`HBC.cpp:413-418`).
