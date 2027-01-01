/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/HBC.h"

#include "HBCIRHooks.h"
#include "hermes/AST/TransformAST.h"
#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/BCGen/HBC/DirectMeta.h"
#endif
#include "hermes/Parser/JSParser.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"
#include "hermes/Support/MemoryBuffer.h"
#include "hermes/Support/SimpleDiagHandler.h"

namespace hermes {
namespace hbc {

std::pair<std::unique_ptr<BCProvider>, std::string> createBCProviderFromSrc(
    std::unique_ptr<Buffer> buffer,
    llvh::StringRef sourceURL,
    llvh::StringRef sourceMap,
    const CompileFlags &compileFlags,
    llvh::StringRef topLevelFunctionName,
    SourceErrorManager::DiagHandlerTy diagHandler,
    void *diagContext,
    const std::function<void(Module &)> &runOptimizationPasses,
    const BytecodeGenerationOptions &defaultBytecodeGenerationOptions) {
  return BCProviderFromSrc::create(
      std::move(buffer),
      sourceURL,
      sourceMap,
      compileFlags,
      topLevelFunctionName,
      diagHandler,
      diagContext,
      runOptimizationPasses,
      defaultBytecodeGenerationOptions);
}

namespace {

/// Data for the compileLazyFunctionWorker.
class LazyCompilationThreadData {
 public:
  /// Input: the bytecode module to compile.
  hbc::BCProviderFromSrc *const provider;
  /// Input: The function ID to compile.
  uint32_t const funcID;
  /// Output: whether the compilation succeeded.
  bool success = false;
  /// Output: the error message, if success=false.
  std::string error{};

  explicit LazyCompilationThreadData(
      hbc::BCProviderFromSrc *provider,
      uint32_t funcID)
      : provider(provider), funcID(funcID) {}
};

/// Worker function for the compileLazyFunction, intended to be run in a
/// thread with a fresh stack to prevent stack overflows.
/// \param argPtr[in/out] pointer to the the LazyCompilationThreadData to use as
///   input/output.
static void compileLazyFunctionWorker(void *argPtr) {
  LazyCompilationThreadData *data =
      reinterpret_cast<LazyCompilationThreadData *>(argPtr);
  hbc::BCProviderFromSrc *provider = data->provider;
  uint32_t funcID = data->funcID;

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  hbc::BytecodeFunction &lazyFunc = bcModule->getFunction(funcID);
  if (const DirectFunctionMeta *directMeta = lazyFunc.getDirectMeta()) {
    Context *contextPtr = provider->getASTContext();
    assert(contextPtr && "missing AST context for direct lazy function");
    Context &context = *contextPtr;
    SourceErrorManager &manager = context.getSourceErrorManager();
    SimpleDiagHandlerRAII outputManager{manager};

    // Free the AST once we're done compiling this function.
    AllocationScope alloc(context.getAllocator());

    parser::JSParser parser(context, directMeta->bufferId, parser::LazyParse);
    parser.setStrictMode(directMeta->outerStrictMode);

    auto optParsed = parser.parseLazyFunction(
        directMeta->nodeKind,
        directMeta->paramYield,
        directMeta->paramAwait,
        directMeta->sourceRange.Start);

    sema::SemContext *semCtx = provider->getSemCtx();
    assert(semCtx && "missing semantic data to compile");

    if (!optParsed) {
      data->success = false;
      data->error = outputManager.getErrorString();
      return;
    }

    ESTree::Node *transformed = hermes::transformASTForCompilation(
        context, /* typed */ false, *optParsed);

    if (!transformed) {
      semCtx->clearPromotedDecls();
      data->success = false;
      data->error = outputManager.getErrorString();
      return;
    }

    auto *funcNode = llvh::cast<ESTree::FunctionLikeNode>(transformed);
    if (!sema::resolveASTLazy(
            context,
            *semCtx,
            funcNode,
            directMeta->semInfo,
            directMeta->hasSuperBinding)) {
      semCtx->clearPromotedDecls();
      data->success = false;
      data->error = outputManager.getErrorString();
      return;
    }

    bool ok = hbc::generateBytecodeFunctionLazyDirect(
        *bcModule,
        provider->shareASTContext(),
        *semCtx,
        funcNode,
        funcID,
        provider->getFileAndSourceMapIdCache(),
        provider->getBytecodeGenerationOptions());
    semCtx->clearPromotedDecls();
    if (!ok) {
      data->success = false;
      data->error = outputManager.haveErrors()
          ? outputManager.getErrorString()
          : "Direct lazy bytecode generation failed";
      return;
    }

    data->success = true;
    return;
  }
  assert(
      !bcModule->isDirectMode() &&
      "Direct BytecodeModule cannot contain IR lazy functions");
#endif

  detail::compileLazyFunctionIR(provider, funcID, data->success, data->error);
}

/// Data for the compileEvalWorker.
class EvalThreadData {
 public:
  /// Input: The source to compile.
  std::unique_ptr<Buffer> src;
  /// Input: the enclosing bytecode module.
  hbc::BCProviderFromSrc *const provider;
  /// Input: The function ID to compile.
  uint32_t const enclosingFuncID;
  /// Input: The CompileFlags to use.
  const CompileFlags &compileFlags;
  /// Input: the lexical scope to perform the eval in.
  uint32_t lexicalScopeIdxInParentFunction;
  /// Input: the physical DirectScopeID for DirectBCGen functions (0 for IR).
  uint32_t directScopeID;
  /// Output: whether the compilation succeeded.
  bool success = false;
  /// Output: Result if success=true.
  std::unique_ptr<BCProviderFromSrc> result{};
  /// Output: the error message, if success=false.
  std::string error{};

  EvalThreadData(
      std::unique_ptr<Buffer> src,
      hbc::BCProviderFromSrc *provider,
      uint32_t enclosingFuncID,
      const CompileFlags &compileFlags,
      uint32_t lexicalScopeIdxInParentFunction,
      uint32_t directScopeID)
      : src(std::move(src)),
        provider(provider),
        enclosingFuncID(enclosingFuncID),
        compileFlags(compileFlags),
        lexicalScopeIdxInParentFunction(lexicalScopeIdxInParentFunction),
        directScopeID(directScopeID) {}
};

static void compileEvalWorker(void *argPtr) {
  EvalThreadData *data = reinterpret_cast<EvalThreadData *>(argPtr);
  hbc::BCProviderFromSrc *provider = data->provider;
  uint32_t enclosingFuncID = data->enclosingFuncID;

  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  hbc::BytecodeFunction &enclosingFunc = bcModule->getFunction(enclosingFuncID);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  if (const DirectFunctionMeta *directMeta = enclosingFunc.getDirectMeta()) {
    Context *contextPtr = provider->getASTContext();
    assert(contextPtr && "missing AST context for direct eval");
    Context &context = *contextPtr;
    SourceErrorManager &manager = context.getSourceErrorManager();
    SimpleDiagHandlerRAII outputManager{manager};

    context.setEmitAsyncBreakCheck(data->compileFlags.emitAsyncBreakCheck);
    context.setEnableES6BlockScoping(data->compileFlags.enableES6BlockScoping);
    context.setEnableAsyncGenerators(data->compileFlags.enableAsyncGenerators);
    context.setDebugInfoSetting(
        data->compileFlags.debug ? DebugInfoSetting::ALL
                                 : DebugInfoSetting::THROWING);

    sema::FunctionInfo *funcInfo = directMeta->semInfo;
    if (!funcInfo) {
      data->success = false;
      data->error = "Unable to find scope data for function in eval";
      return;
    }
    sema::LexicalScope *lexScope =
        funcInfo->getScopes()[data->lexicalScopeIdxInParentFunction];

    // Free the AST once we're done compiling this function.
    AllocationScope alloc(context.getAllocator());

    int fileBufId = context.getSourceErrorManager().addNewSourceBuffer(
        std::make_unique<HermesLLVMMemoryBuffer>(std::move(data->src), "eval"));

    auto parserMode = parser::FullParse;
    if (context.isLazyCompilation() && data->compileFlags.lazy) {
      auto preParser = parser::JSParser::preParseBuffer(
          context, fileBufId, data->compileFlags.strict);
      if (!preParser) {
        data->success = false;
        data->error = outputManager.getErrorString();
        return;
      }
      preParser->registerMagicURLs();
      parserMode = parser::LazyParse;
    }

    parser::JSParser parser(context, fileBufId, parserMode);
    parser.setStrictMode(data->compileFlags.strict);

    auto optParsed = parser.parse();
    if (!optParsed) {
      data->success = false;
      data->error = outputManager.getErrorString();
      return;
    }

    if (parserMode != parser::LazyParse) {
      parser.registerMagicURLs();
    }

    std::shared_ptr<sema::SemContext> semCtx =
        std::make_shared<sema::SemContext>(
            context, provider->shareSemCtx(), lexScope);

    ESTree::ProgramNode *program = llvh::cast_or_null<ESTree::ProgramNode>(
        hermes::transformASTForCompilation(
            context, /* typed */ false, *optParsed));

    if (!program ||
        !sema::resolveASTInScope(
            context,
            *semCtx,
            program,
            directMeta->semInfo,
            directMeta->hasSuperBinding)) {
      semCtx->clearPromotedDecls();
      data->success = false;
      data->error = outputManager.getErrorString();
      return;
    }

    BytecodeGenerationOptions bcGenOpts =
        provider->getBytecodeGenerationOptions();
    bcGenOpts.verifyIR = data->compileFlags.verifyIR;

    // Direct eval gets its own FileAndSourceMapIdCache, never reusing the
    // parent provider's.
    FileAndSourceMapIdCache evalDebugIdCache{};
    auto bm = hbc::generateBytecodeModuleForEvalDirect(
        provider->shareASTContext(),
        *semCtx,
        program,
        *directMeta,
        data->lexicalScopeIdxInParentFunction,
        data->directScopeID,
        bcGenOpts,
        evalDebugIdCache);
    semCtx->clearPromotedDecls();
    if (!bm) {
      data->success = false;
      data->error = outputManager.haveErrors()
          ? outputManager.getErrorString()
          : "Direct eval bytecode generation failed";
      return;
    }

    auto evalProvider = BCProviderFromSrc::createFromBytecodeModule(
        std::move(bm),
        BCProviderFromSrc::CompilationData{
            provider->getBytecodeGenerationOptions(),
            nullptr,
            semCtx,
            provider->shareASTContext(),
            program->getSourceRange()});
    evalProvider->getFileAndSourceMapIdCache() = std::move(evalDebugIdCache);
    data->success = true;
    data->result = std::move(evalProvider);
    return;
  }
#endif

  Function *F = enclosingFunc.getFunctionIR();
  if (!F) {
    data->success = false;
    data->error =
        "Unable to find scope data for local eval (generators are unsupported)";
    return;
  }

  detail::compileEvalIR(
      std::move(data->src),
      provider,
      F,
      data->compileFlags,
      data->lexicalScopeIdxInParentFunction,
      data->success,
      data->result,
      data->error);
}

} // namespace

std::pair<bool, llvh::StringRef> compileLazyFunction(
    hbc::BCProvider *baseProvider,
    uint32_t funcID) {
  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider);

  if (auto errMsgOpt = provider->getBytecodeModule()
                           ->getFunction(funcID)
                           .getLazyCompileError()) {
    return {false, *errMsgOpt};
  }

  // Use this callback-style API to reduce conflicts with stable for now.
  LazyCompilationThreadData data{provider, funcID};
  compileLazyFunctionWorker(&data);

  if (data.success) {
    return std::make_pair(true, llvh::StringRef{});
  } else {
    BytecodeFunction &bcFunc =
        provider->getBytecodeModule()->getFunction(funcID);
    bcFunc.setLazyCompileError(std::move(data.error));
    return std::make_pair(false, *bcFunc.getLazyCompileError());
  }
}

SMLoc findSMLocFromCoords(
    hbc::BCProvider *baseProvider,
    uint32_t line,
    uint32_t col) {
  if (!llvh::isa<BCProviderFromSrc>(baseProvider))
    return SMLoc{};

  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  Context *ctx = provider->getASTContext();
  if (!ctx && provider->getModule()) {
    ctx = detail::getModuleContext(provider->getModule());
  }
  if (!ctx)
    return SMLoc{};

  SMRange globalRange = provider->getGlobalSourceRange();
  if (!globalRange.isValid()) {
    hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
    assert(bcModule && "no bytecode module while debugging");
    hbc::BytecodeFunction &globalFunc =
        bcModule->getFunction(provider->getGlobalFunctionIndex());
    if (const DirectFunctionMeta *meta = globalFunc.getDirectMeta()) {
      globalRange = meta->sourceRange;
    } else if (Function *F = globalFunc.getFunctionIR()) {
      globalRange = detail::getFunctionIRSourceRange(F);
    }
  }
  if (!globalRange.isValid())
    return SMLoc{};

  SourceErrorManager &manager = ctx->getSourceErrorManager();

  // Convert the coords to SMLoc to check for membership, because that's simpler
  // than converting the exclusive end SMLoc of the function to coords,
  // plus it only requires one conversion.
  SourceErrorManager::SourceCoords coords{
      manager.findBufferIdForLoc(globalRange.Start), line, col};
#else
  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  assert(bcModule && "no bytecode module while debugging");
  hbc::BytecodeFunction &globalFunc =
      bcModule->getFunction(provider->getGlobalFunctionIndex());
  Function *F = globalFunc.getFunctionIR();
  assert(F && "no IR for global function while debugging");

  SourceErrorManager &manager =
      detail::getModuleContext(provider->getModule())->getSourceErrorManager();

  // Convert the coords to SMLoc to check for membership, because that's simpler
  // than converting the exclusive end SMLoc of the function to coords,
  // plus it only requires one conversion.
  SourceErrorManager::SourceCoords coords{
      manager.findBufferIdForLoc(detail::getFunctionIRSourceRange(F).Start),
      line,
      col};
#endif
  return manager.findSMLocFromCoords(coords);
}

SMRange findSMRangeForLine(hbc::BCProvider *baseProvider, uint32_t line) {
  if (!llvh::isa<BCProviderFromSrc>(baseProvider))
    return SMRange{};

  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  Context *ctx = provider->getASTContext();
  if (!ctx && provider->getModule()) {
    ctx = detail::getModuleContext(provider->getModule());
  }
  if (!ctx)
    return SMRange{};

  SMRange globalRange = provider->getGlobalSourceRange();
  if (!globalRange.isValid()) {
    hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
    assert(bcModule && "no bytecode module while debugging");
    hbc::BytecodeFunction &globalFunc =
        bcModule->getFunction(provider->getGlobalFunctionIndex());
    if (const DirectFunctionMeta *meta = globalFunc.getDirectMeta()) {
      globalRange = meta->sourceRange;
    } else if (Function *F = globalFunc.getFunctionIR()) {
      globalRange = detail::getFunctionIRSourceRange(F);
    }
  }
  if (!globalRange.isValid())
    return SMRange{};

  SourceErrorManager &manager = ctx->getSourceErrorManager();

  // Convert the coords to SMLoc to check for membership, because that's simpler
  // than converting the exclusive end SMLoc of the function to coords,
  // plus it only requires one conversion.
  return manager.findSMRangeForLine(
      manager.findBufferIdForLoc(globalRange.Start), line);
#else
  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  assert(bcModule && "no bytecode module while debugging");
  hbc::BytecodeFunction &globalFunc =
      bcModule->getFunction(provider->getGlobalFunctionIndex());
  Function *F = globalFunc.getFunctionIR();
  assert(F && "no IR for global function while debugging");

  SourceErrorManager &manager =
      detail::getModuleContext(provider->getModule())->getSourceErrorManager();

  // Convert the coords to SMLoc to check for membership, because that's simpler
  // than converting the exclusive end SMLoc of the function to coords,
  // plus it only requires one conversion.
  return manager.findSMRangeForLine(
      manager.findBufferIdForLoc(detail::getFunctionIRSourceRange(F).Start),
      line);
#endif
}

llvh::Optional<llvh::StringRef> findSourceText(hbc::BCProvider *baseProvider) {
  auto *provider = llvh::dyn_cast<BCProviderFromSrc>(baseProvider);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  if (!provider)
    return llvh::None;

  Context *ctx = provider->getASTContext();
  if (!ctx && provider->getModule()) {
    ctx = detail::getModuleContext(provider->getModule());
  }
  if (!ctx)
    return llvh::None;

  SMRange globalRange = provider->getGlobalSourceRange();
  if (!globalRange.isValid()) {
    hbc::BytecodeFunction &globalFunc =
        provider->getBytecodeModule()->getFunction(
            provider->getGlobalFunctionIndex());
    if (const DirectFunctionMeta *meta = globalFunc.getDirectMeta()) {
      globalRange = meta->sourceRange;
    } else if (Function *F = globalFunc.getFunctionIR()) {
      globalRange = detail::getFunctionIRSourceRange(F);
    }
  }
  if (!globalRange.isValid())
    return llvh::None;

  // A local eval compiles into its caller's Context, which then holds more
  // than one buffer; the global function's location picks this module's.
  const llvh::MemoryBuffer *buffer =
      ctx->getSourceErrorManager().findBufferForLoc(globalRange.Start);
#else
  if (!provider || !provider->getModule())
    return llvh::None;

  hbc::BytecodeFunction &globalFunc =
      provider->getBytecodeModule()->getFunction(
          provider->getGlobalFunctionIndex());
  Function *F = globalFunc.getFunctionIR();
  if (!F)
    return llvh::None;

  // A local eval compiles into its caller's Context, which then holds more
  // than one buffer; the global function's location picks this module's.
  const llvh::MemoryBuffer *buffer =
      detail::getModuleContext(provider->getModule())
          ->getSourceErrorManager()
          .findBufferForLoc(detail::getFunctionIRSourceRange(F).Start);
#endif
  if (!buffer)
    return llvh::None;
  return buffer->getBuffer();
}

bool coordsInLazyFunction(
    hbc::BCProvider *baseProvider,
    uint32_t funcID,
    SMLoc loc,
    OptValue<SMLoc> end) {
  auto *provider = llvh::cast<BCProviderFromSrc>(baseProvider);
  hbc::BytecodeModule *bcModule = provider->getBytecodeModule();
  hbc::BytecodeFunction &lazyFunc = bcModule->getFunction(funcID);
  assert(lazyFunc.isLazy() && "function is not lazy");
  SMRange sourceRange;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  if (const DirectFunctionMeta *meta = lazyFunc.getDirectMeta()) {
    sourceRange = meta->sourceRange;
  } else
#endif
  {
    Function *F = lazyFunc.getFunctionIR();
    assert(F && "no lazy IR for lazy function");
    sourceRange = detail::getFunctionIRSourceRange(F);
  }

  if (!loc.isValid())
    return false;

  bool startsIn = sourceRange.Start.getPointer() <= loc.getPointer() &&
      loc.getPointer() < sourceRange.End.getPointer();
  // If the loc is in the function, we're done.
  if (startsIn)
    return true;

  // If the end is specified, check if the range is larger than the function.
  if (end.hasValue()) {
    return loc.getPointer() <= sourceRange.Start.getPointer() &&
        sourceRange.End.getPointer() <= end.getValue().getPointer();
  }

  // Otherwise, failed.
  return false;
}

std::pair<std::unique_ptr<BCProvider>, std::string> compileEvalModule(
    std::unique_ptr<Buffer> src,
    hbc::BCProvider *provider,
    uint32_t enclosingFuncID,
    const CompileFlags &compileFlags,
    uint32_t lexicalScopeIdxInParentFunction,
    uint32_t directScopeID) {
  hbc::BCProviderFromSrc *providerFromSrc =
      llvh::dyn_cast<hbc::BCProviderFromSrc>(provider);
  if (!providerFromSrc) {
    return std::make_pair(
        std::unique_ptr<BCProviderFromSrc>{},
        "Code compiled without support for eval");
  }
  // Use this callback-style API to reduce conflicts with stable for now.
  EvalThreadData data{
      std::move(src),
      providerFromSrc,
      enclosingFuncID,
      compileFlags,
      lexicalScopeIdxInParentFunction,
      directScopeID};
  compileEvalWorker(&data);

  return data.success
      ? std::make_pair(std::move(data.result), "")
      : std::make_pair(std::unique_ptr<BCProviderFromSrc>{}, data.error);
}

/// \return true if \p decl should be shown when collecting variables.
static bool shouldListDecl(sema::Decl *decl) {
  if (decl->special == sema::Decl::Special::Arguments)
    return false;
  switch (decl->kind) {
    case sema::Decl::Kind::Let:
    case sema::Decl::Kind::Const:
    case sema::Decl::Kind::Catch:
    case sema::Decl::Kind::ES5Catch:
    case sema::Decl::Kind::Var:
    case sema::Decl::Kind::Parameter:
      return true;
    default:
      return false;
  }
}

/// \return the sema::FunctionInfo for function \p funcID, living in \p
/// BCProvider, or nullptr if none can be found.
static const sema::FunctionInfo *getFunctionInfo(
    hbc::BCProvider *provider,
    uint32_t funcID) {
  hbc::BCProviderFromSrc *providerFromSrc =
      llvh::dyn_cast<hbc::BCProviderFromSrc>(provider);
  if (!providerFromSrc) {
    return nullptr;
  }
  hbc::BytecodeModule *bcModule = providerFromSrc->getBytecodeModule();
  hbc::BytecodeFunction &bcFunc = bcModule->getFunction(funcID);
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  if (const DirectFunctionMeta *meta = bcFunc.getDirectMeta()) {
    return meta->semInfo;
  }
#endif
  Function *F = bcFunc.getFunctionIR();
  if (!F) {
    return nullptr;
  }
  return detail::getFunctionIRSemInfo(F);
}

std::vector<uint32_t> getVariableCounts(
    hbc::BCProvider *provider,
    uint32_t funcID,
    uint32_t lexicalScopeIdxInParentFunction,
    uint32_t directScopeID) {
  (void)directScopeID;
  auto *funcInfo = getFunctionInfo(provider, funcID);
  if (!funcInfo)
    return std::vector<uint32_t>({0});
  sema::LexicalScope *lexScope =
      funcInfo->getScopes()[lexicalScopeIdxInParentFunction];
  assert(lexScope && "lexical scope cannot be null.");
  std::vector<uint32_t> counts;
  for (auto *cur = lexScope; cur; cur = cur->parentScope) {
    counts.push_back(llvh::count_if(cur->decls, shouldListDecl));
  }
  return counts;
}

VariableInfoAtDepth getVariableInfoAtDepth(
    hbc::BCProvider *provider,
    uint32_t funcID,
    uint32_t depth,
    uint32_t variableIndex,
    uint32_t lexicalScopeIdxInParentFunction,
    uint32_t directScopeID) {
  auto *funcInfo = getFunctionInfo(provider, funcID);
  if (!funcInfo)
    return {};
  sema::LexicalScope *lexScope =
      funcInfo->getScopes()[lexicalScopeIdxInParentFunction];
  assert(lexScope && "lexical scope cannot be null.");
  auto *beginLexScope = lexScope;
  for (size_t i = 0; i < depth; i++) {
    lexScope = lexScope->parentScope;
    assert(lexScope && "depth out of bounds");
  }

  /// In order to avoid having to search through the entire `decls` array each
  /// time, the result of the last call is cached, and used to try to restart
  /// the search from that point. This struct is the cache information.
  struct CachedValues {
    // The lexical scope queried.
    sema::LexicalScope *lexScope = nullptr;
    // The variable index queried.
    uint32_t variableIndex = UINT32_MAX;
    // The resulting index into the lexical scope's decl that satisfies the
    // variableIndex search.
    uint32_t declIdx = UINT32_MAX;
  };
  hbc::BCProviderFromSrc *providerFromSrc =
      llvh::cast<hbc::BCProviderFromSrc>(provider);
  sema::SemContext *semCtx = providerFromSrc->getSemCtx();
  if (!semCtx->customData2) {
    // The lifetime of this cache has to be tied to the lifetime of the
    // SemContext. A SemContext could be destoryed and allocated again. there's
    // then a potential for a new LexicalScope in the same place but with
    // different data. Use shared_ptr to make sure it isn't accessible after the
    // SemContext is freed.
    semCtx->customData2 = std::make_shared<CachedValues>();
  }
  auto *cache = static_cast<CachedValues *>(semCtx->customData2.get());

  const auto &decls = lexScope->decls;
  // This is how many listable decls we need to find in order to satisfy the
  // search for \p variableIdx.
  uint32_t targetListableDeclsSeen = variableIndex + 1;
  // The index we found the matching decl. Initialized to out of bounds.
  uint32_t declIdx = 0;
  // When iterating through the decls, how many user-presentable decls have been
  // seen.
  uint32_t listableDeclsSeen;
  uint32_t beginDeclIdx;
  // Only reuse the cached values when searching for a subsequent variableIdx on
  // the same lexical scope as last time.
  if (lexScope == cache->lexScope && variableIndex > cache->variableIndex) {
    beginDeclIdx = cache->declIdx;
    listableDeclsSeen = cache->variableIndex;
  } else {
    beginDeclIdx = 0;
    listableDeclsSeen = 0;
  }
  for (size_t i = beginDeclIdx, e = decls.size(); i < e; ++i) {
    if (shouldListDecl(decls[i])) {
      if (++listableDeclsSeen == targetListableDeclsSeen) {
        declIdx = i;
        break;
      }
    }
  }
  assert(
      listableDeclsSeen == targetListableDeclsSeen &&
      "variable at variableIdx not found");
  sema::Decl *decl = decls[declIdx];

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  hbc::BytecodeModule *bcModule = providerFromSrc->getBytecodeModule();
  hbc::BytecodeFunction &bcFunc = bcModule->getFunction(funcID);

  // Physical slot lookup second: Direct functions walk DirectScopeTable via
  // directScopeID; IR functions walk VariableScope chains.
  if (const DirectFunctionMeta *meta = bcFunc.getDirectMeta()) {
    const auto *beginTable = static_cast<const DirectScopeTable *>(
        semCtx->getDirectScopeTable().get());
    const DirectScopeTable::ScopeEntry *beginEntry =
        beginTable ? beginTable->getScopeEntry(directScopeID) : nullptr;
    if (!beginEntry && meta->parentScopeTable) {
      beginTable = meta->parentScopeTable;
      beginEntry = beginTable->getScopeEntry(directScopeID);
    }
    if (!beginEntry) {
      return {};
    }
    const DirectScopeTable *walkTable = beginTable;
    const DirectScopeTable::ScopeEntry *walkEntry = beginEntry;
    while (walkEntry) {
      auto it = walkTable->declSlots.find({walkEntry->id, decl});
      if (it != walkTable->declSlots.end()) {
        uint32_t varScopeDepth = beginEntry->envDepth - walkEntry->envDepth;
        cache->lexScope = lexScope;
        cache->variableIndex = variableIndex;
        cache->declIdx = declIdx;
        return {decl->name.str(), varScopeDepth, it->second};
      }
      if (walkEntry->parentID == kInvalidDirectScopeID ||
          !walkEntry->parentTable) {
        break;
      }
      walkTable = walkEntry->parentTable;
      walkEntry = walkTable->getScopeEntry(walkEntry->parentID);
    }
    return {};
  }
#else
  (void)directScopeID;
#endif

  auto [varScopeDepth, slotInEnv] =
      detail::getVariableInfoAtDepthIR(decl, beginLexScope, lexScope);
  cache->lexScope = lexScope;
  cache->variableIndex = variableIndex;
  cache->declIdx = declIdx;
  return {decl->name.str(), varScopeDepth, slotInEnv};
}

} // namespace hbc
} // namespace hermes
