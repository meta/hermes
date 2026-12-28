/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "BytecodeGenerator.h"
#include "HBCIRHooks.h"

#include "hermes/AST/TransformAST.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/IR/IR.h"
#include "hermes/IRGen/IRGen.h"
#include "hermes/Optimizer/PassManager/Pipeline.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"
#include "hermes/Support/MemoryBuffer.h"
#include "hermes/Support/PerfSection.h"
#include "hermes/Support/SimpleDiagHandler.h"

#define DEBUG_TYPE "hbc-backend"

namespace hermes {
namespace hbc {

bool hasIRCompiler() {
  return true;
}

void fullOptimizationPipeline(Module &M) {
  hermes::runFullOptimizationPasses(M);
}

/// Bytecode cannot call native functions. Report an error for every function
/// that the program of \p M declares with extern_c, also if it is not used, so
/// that the result does not depend on the optimization level.
/// \return true if there is none.
static bool checkNoNativeExterns(Module *M) {
  auto externs = M->getContext().getNativeContext().getAllExterns();
  for (NativeExtern *ne : externs) {
    M->getContext().getSourceErrorManager().error(
        ne->loc(), "extern_c is not supported in bytecode");
  }
  return externs.empty();
}

std::unique_ptr<BytecodeModule> generateBytecodeModule(
    Module *M,
    Function *entryPoint,
    const BytecodeGenerationOptions &options,
    hermes::OptValue<uint32_t> segment,
    std::unique_ptr<BCProviderBase> baseBCProvider) {
  if (!checkNoNativeExterns(M))
    return nullptr;

  PerfSection perf("Bytecode Generation");
  auto bm = std::make_unique<BytecodeModule>();
  FileAndSourceMapIdCache debugIdCache{};

  bool success =
      BytecodeModuleGenerator{
          *bm, M, debugIdCache, options, std::move(baseBCProvider)}
          .generate(entryPoint, segment);
  if (success) {
    bm->nextTemplateObjectIDMut() = M->getNextTemplateObjectID();
  }

  return success ? std::move(bm) : nullptr;
}

bool generateBytecodeFunctionLazy(
    BytecodeModule &bm,
    Module *M,
    Function *lazyFunc,
    uint32_t lazyFuncID,
    FileAndSourceMapIdCache &debugIdCache,
    const BytecodeGenerationOptions &options) {
  return BytecodeModuleGenerator{bm, M, debugIdCache, options, nullptr}
      .generateLazyFunctions(lazyFunc, lazyFuncID);
}

std::unique_ptr<BytecodeModule> generateBytecodeModuleForEval(
    Module *M,
    Function *entryPoint,
    const BytecodeGenerationOptions &options) {
  PerfSection perf("Bytecode Generation");
  auto bm = std::make_unique<BytecodeModule>();
  FileAndSourceMapIdCache debugIdCache{};

  bool success = BytecodeModuleGenerator{*bm, M, debugIdCache, options, nullptr}
                     .generateForEval(entryPoint);
  if (success) {
    bm->nextTemplateObjectIDMut() = M->getNextTemplateObjectID();
  }

  return success ? std::move(bm) : nullptr;
}

ScopedTemplateObjectIDCounter::ScopedTemplateObjectIDCounter(
    Module &mod,
    BytecodeModule &bm)
    : mod_(mod),
      prevCounter_(
          mod_.setExternalTemplateIDCounter(&bm.nextTemplateObjectIDMut())) {}

ScopedTemplateObjectIDCounter::~ScopedTemplateObjectIDCounter() {
  mod_.setExternalTemplateIDCounter(prevCounter_);
}

namespace detail {

void destroyFunctionIR(Function *F) {
  assert(F && "destroyFunctionIR requires non-null Function");
  F->replaceAllUsesWith(nullptr);
  // Eager functions retained for eval can still be in the main list.
  if (F->isInCompiledFunctions()) {
    F->eraseFromCompiledFunctionsNoDestroy();
  } else {
    F->eraseFromParentNoDestroy();
  }
  Value::destroy(F);
}

bool isFunctionIRLazy(const Function *F) {
  assert(F && "isFunctionIRLazy requires non-null Function");
  return F->isLazy();
}

void resetModuleForMoreCompilation(Module *M) {
  assert(M && "resetModuleForMoreCompilation requires non-null Module");
  M->resetForMoreCompilation();
}

std::shared_ptr<Context> shareModuleContext(const Module *M) {
  assert(M && "shareModuleContext requires non-null Module");
  return M->shareContext();
}

bool isModuleLazyCompilation(const Module *M) {
  assert(M && "isModuleLazyCompilation requires non-null Module");
  return M->getContext().isLazyCompilation();
}

Context *getModuleContext(Module *M) {
  assert(M && "getModuleContext requires non-null Module");
  return &M->getContext();
}

std::pair<std::unique_ptr<BCProviderFromSrc>, std::string>
createBCProviderFromSrcIR(
    const std::shared_ptr<Context> &context,
    const std::shared_ptr<sema::SemContext> &semCtx,
    ESTree::ProgramNode *program,
    SMRange parsedSourceRange,
    llvh::StringRef topLevelFunctionName,
    const BytecodeGenerationOptions &opts,
    const std::function<void(Module &)> &runOptimizationPasses,
    const std::function<std::string()> &getErrorString) {
  auto M = std::make_shared<Module>(context);
  hermes::generateIRFromESTree(M.get(), *semCtx, program, topLevelFunctionName);
  if (context->getSourceErrorManager().getErrorCount() > 0) {
    return {nullptr, getErrorString()};
  }

  if (runOptimizationPasses)
    runOptimizationPasses(*M);

  auto BM =
      hbc::generateBytecodeModule(M.get(), M->getTopLevelFunction(), opts);
  if (context->getSourceErrorManager().getErrorCount() > 0) {
    return {nullptr, getErrorString()};
  }
  bool keepCompilationData =
      context->getDebugInfoSetting() == DebugInfoSetting::ALL ||
      context->isLazyCompilation();
  auto result = BCProviderFromSrc::createFromBytecodeModule(
      std::move(BM),
      BCProviderFromSrc::CompilationData{
          opts,
          keepCompilationData ? M : nullptr,
          keepCompilationData ? semCtx : nullptr
#ifdef HERMES_ENABLE_DIRECT_BCGEN
          ,
          keepCompilationData ? (M ? M->shareContext() : context) : nullptr,
          keepCompilationData ? parsedSourceRange : SMRange{}
#endif
      });

  return {std::move(result), std::string{}};
}

void compileLazyFunctionIR(
    BCProviderFromSrc *provider,
    uint32_t funcID,
    bool &success,
    std::string &error) {
  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  hbc::BytecodeFunction &lazyFunc = bcModule->getFunction(funcID);
  Function *F = lazyFunc.getFunctionIR();
  assert(F && "no lazy IR for lazy function");

  Module *lazyModule = F->getParent();

  SourceErrorManager &manager =
      lazyModule->getContext().getSourceErrorManager();
  SimpleDiagHandlerRAII outputManager{manager};
  Context &context = lazyModule->getContext();

  const LazyCompilationDataInst *lazyDataInst = F->getLazyCompilationDataInst();
  assert(lazyDataInst && "function must be lazy");
  const LazyCompilationData &lazyData = lazyDataInst->getData();

  LLVM_DEBUG(
      llvh::dbgs() << "Compiling lazy " << F->getDescriptiveDefinitionKindStr()
                   << ": " << F->getOriginalOrInferredName() << " @ ";
      manager.dumpCoords(llvh::dbgs(), F->getSourceRange().Start);
      llvh::dbgs() << "\n");

  // Free the AST once we're done compiling this function.
  AllocationScope alloc(context.getAllocator());

  parser::JSParser parser(context, lazyData.bufferId, parser::LazyParse);

  // Note: we don't know the parent's strictness, which we need to pass, but
  // we can just use the child's strictness, which is always stricter or equal
  // to the parent's.
  parser.setStrictMode(lazyData.strictMode);

  auto optParsed = parser.parseLazyFunction(
      lazyData.nodeKind,
      lazyData.paramYield,
      lazyData.paramAwait,
      F->getSourceRange().Start);

  sema::SemContext *semCtx = provider->getSemCtx();
  assert(semCtx && "missing semantic data to compile");

  if (!optParsed) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  ESTree::Node *transformed = hermes::transformASTForCompilation(
      context, /* typed */ false, *optParsed);

  // A non-null home object means the parent function context could reference
  // super.
  bool parentHadSuperBinding = lazyDataInst->getHomeObject();
  // If parsing or resolution fails, report the error and return.
  if (!transformed ||
      !sema::resolveASTLazy(
          context,
          *semCtx,
          llvh::cast<ESTree::FunctionLikeNode>(transformed),
          lazyData.semInfo,
          parentHadSuperBinding)) {
    semCtx->clearPromotedDecls();
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  assert(F && "no IR to compileLazyFunction");

  Function *func = nullptr;
  {
    ScopedTemplateObjectIDCounter templateIDCounter(*lazyModule, *bcModule);
    func = hermes::generateLazyFunctionIR(
        F, llvh::cast<ESTree::FunctionLikeNode>(transformed), *semCtx);
  }
  if (outputManager.haveErrors()) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  Module *M = provider->getModule();
  assert(M && "missing IR data to compile");
  if (!hbc::generateBytecodeFunctionLazy(
          *provider->getBytecodeModule(),
          M,
          func,
          funcID,
          provider->getFileAndSourceMapIdCache(),
          provider->getBytecodeGenerationOptions())) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  success = true;
}

void compileEvalIR(
    std::unique_ptr<Buffer> src,
    BCProviderFromSrc *provider,
    Function *F,
    const CompileFlags &compileFlags,
    uint32_t lexicalScopeIdxInParentFunction,
    bool &success,
    std::unique_ptr<BCProviderFromSrc> &result,
    std::string &error) {
  assert(F && "compileEvalIR requires non-null enclosing IR function");
  Module *evalModule = F->getParent();

  SourceErrorManager &manager =
      evalModule->getContext().getSourceErrorManager();
  SimpleDiagHandlerRAII outputManager{manager};
  Context &context = evalModule->getContext();

  context.setEmitAsyncBreakCheck(compileFlags.emitAsyncBreakCheck);
  context.setEnableES6BlockScoping(compileFlags.enableES6BlockScoping);
  context.setEnableAsyncGenerators(compileFlags.enableAsyncGenerators);
  context.setDebugInfoSetting(
      compileFlags.debug ? DebugInfoSetting::ALL : DebugInfoSetting::THROWING);

  EvalCompilationDataInst *evalDataInst = F->getEvalCompilationDataInst();
  if (!evalDataInst) {
    success = false;
    error = "Unable to find scope data for function in eval";
    return;
  }
  const EvalCompilationData &evalData = evalDataInst->getData();
  auto *funcInfo = evalData.semInfo;
  sema::LexicalScope *lexScope =
      funcInfo->getScopes()[lexicalScopeIdxInParentFunction];

  // Free the AST once we're done compiling this function.
  AllocationScope alloc(context.getAllocator());

  int fileBufId = context.getSourceErrorManager().addNewSourceBuffer(
      std::make_unique<HermesLLVMMemoryBuffer>(std::move(src), "eval"));

  auto parserMode = parser::FullParse;

  // NOTE: We don't use lazy compilation if eval requests it but the AST Context
  // doesn't allow it.
  // Eager compilation is really just a version of lazy compilation with very
  // small functions, so it won't violate invariants on what the caller is
  // expecting. e.g. when 'eval' calls this function with lazy compilation
  // enabled, it copies the source into the MemoryBuffer.
  if (context.isLazyCompilation() && compileFlags.lazy) {
    auto preParser = parser::JSParser::preParseBuffer(
        context, fileBufId, compileFlags.strict);
    if (!preParser) {
      success = false;
      error = outputManager.getErrorString();
      return;
    }
    preParser->registerMagicURLs();
    parserMode = parser::LazyParse;
  }

  parser::JSParser parser(context, fileBufId, parserMode);
  parser.setStrictMode(compileFlags.strict);

  auto optParsed = parser.parse();
  if (!optParsed) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  if (optParsed && parserMode != parser::LazyParse) {
    parser.registerMagicURLs();
  }

  // Make a new SemContext which is a child of the SemContext we're referring
  // to, allowing it to be freed when the eval is complete and the
  // BCProviderFromSrc is destroyed.
  std::shared_ptr<sema::SemContext> semCtx = std::make_shared<sema::SemContext>(
      context, provider->shareSemCtx(), lexScope);

  ESTree::ProgramNode *program = llvh::cast_or_null<ESTree::ProgramNode>(
      hermes::transformASTForCompilation(
          context, /* typed */ false, *optParsed));

  // A non-null home object means the parent function context could reference
  // super.
  bool parentHadSuperBinding = evalDataInst->getHomeObject() != nullptr;
  // If parsing or resolution fails, report the error and return.
  if (!program ||
      !sema::resolveASTInScope(
          context, *semCtx, program, evalData.semInfo, parentHadSuperBinding)) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  Function *newFunc =
      hermes::generateEvalIR(F->getParent(), evalDataInst, program, *semCtx);
  if (outputManager.haveErrors()) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  BytecodeGenerationOptions bcGenOpts =
      provider->getBytecodeGenerationOptions();
  bcGenOpts.verifyIR = compileFlags.verifyIR;

  Module *M = provider->getModule();
  assert(M && "missing IR data to compile");
  auto bm = hbc::generateBytecodeModuleForEval(M, newFunc, bcGenOpts);
  if (!bm) {
    success = false;
    error = outputManager.getErrorString();
    return;
  }

  success = true;
  result = BCProviderFromSrc::createFromBytecodeModule(
      std::move(bm),
      BCProviderFromSrc::CompilationData{
          provider->getBytecodeGenerationOptions(),
          provider->shareModule(),
          semCtx
#ifdef HERMES_ENABLE_DIRECT_BCGEN
          ,
          provider->shareASTContext() ? provider->shareASTContext()
                                      : M->shareContext(),
          llvh::cast<ESTree::ProgramNode>(*optParsed)->getSourceRange()
#endif
      });
}

SMRange getFunctionIRSourceRange(Function *F) {
  assert(F && "getFunctionIRSourceRange requires non-null Function");
  return F->getSourceRange();
}

const sema::FunctionInfo *getFunctionIRSemInfo(Function *F) {
  assert(F && "getFunctionIRSemInfo requires non-null Function");
  auto *evalInst = F->getEvalCompilationDataInst();
  if (!evalInst) {
    return nullptr;
  }
  return evalInst->getData().semInfo;
}

std::pair<uint32_t, uint32_t> getVariableInfoAtDepthIR(
    sema::Decl *decl,
    sema::LexicalScope *beginLexScope,
    sema::LexicalScope *lexScope) {
  auto *varForDecl = static_cast<Variable *>(getDeclCustomData(decl));

  // Calculate how many steps is required to get to the target VariableScope.
  VariableScope *curVS = getLexicalScopeCustomData(beginLexScope);
  VariableScope *targetVS = getLexicalScopeCustomData(lexScope);
  assert(curVS && targetVS && "VariableScope must be set for lexical scopes");
  uint32_t varScopeDepth = 0;
  for (; curVS; curVS = curVS->getParentScope()) {
    if (curVS == targetVS) {
      break;
    }
    ++varScopeDepth;
  }
  assert(curVS && "target VariableScope could not be reached");
  return {varScopeDepth, varForDecl->getIndexInVariableList()};
}

} // namespace detail
} // namespace hbc
} // namespace hermes

#undef DEBUG_TYPE
