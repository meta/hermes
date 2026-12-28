/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"

#include "HBCIRHooks.h"
#include "hermes/AST/TransformAST.h"
#ifdef HERMES_ENABLE_DIRECT_BCGEN
#include "hermes/BCGen/HBC/DirectBCGen.h"
#endif
#include "hermes/BCGen/HBC/HBC.h"
#include "hermes/Parser/JSParser.h"
#include "hermes/Runtime/Libhermes.h"
#include "hermes/Sema/SemContext.h"
#include "hermes/Sema/SemResolve.h"
#include "hermes/SourceMap/SourceMapParser.h"
#include "hermes/SourceMap/SourceMapTranslator.h"
#include "hermes/Support/MemoryBuffer.h"
#include "hermes/Support/SimpleDiagHandler.h"

namespace hermes {
namespace hbc {

namespace {
bool isSingleFunctionExpression(ESTree::NodePtr ast) {
  auto *prog = llvh::dyn_cast<ESTree::ProgramNode>(ast);
  if (!prog) {
    return false;
  }
  ESTree::NodeList &body = prog->_body;
  if (body.size() != 1) {
    return false;
  }
  auto *exprStatement =
      llvh::dyn_cast<ESTree::ExpressionStatementNode>(&body.front());
  if (!exprStatement) {
    return false;
  }
  return llvh::isa<ESTree::FunctionExpressionNode>(
             exprStatement->_expression) ||
      llvh::isa<ESTree::ArrowFunctionExpressionNode>(
             exprStatement->_expression);
}
} // namespace

BCProviderFromSrc::CompilationData::CompilationData(
    const BytecodeGenerationOptions &genOptions,
    const std::shared_ptr<Module> &M,
    const std::shared_ptr<sema::SemContext> &semCtx
#ifdef HERMES_ENABLE_DIRECT_BCGEN
    ,
    const std::shared_ptr<Context> &astContext,
    SMRange globalSourceRange
#endif
    )
    : genOptions(genOptions),
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      astContext(
          astContext ? astContext
                     : (M ? detail::shareModuleContext(M.get()) : nullptr)),
#endif
      M(M),
      semCtx(semCtx)
#ifdef HERMES_ENABLE_DIRECT_BCGEN
      ,
      globalSourceRange(globalSourceRange)
#endif
{
}

bool BCProviderFromSrc::allowPersistent() const {
  // Persistent RuntimeModules are only supported when there is no lazy
  // compilation that could create new functions.
  if (compilationData_.M &&
      detail::isModuleLazyCompilation(compilationData_.M.get()))
    return false;
#ifdef HERMES_ENABLE_DIRECT_BCGEN
  if (compilationData_.astContext &&
      compilationData_.astContext->isLazyCompilation())
    return false;
#endif
  return true;
}

BCProviderFromSrc::BCProviderFromSrc(
    std::unique_ptr<hbc::BytecodeModule> &&module,
    CompilationData &&compilationData)
    : BCProviderBase(BCProviderKind::BCProviderFromSrc),
      compilationData_(std::move(compilationData)),
      module_(std::move(module)) {
  setBytecodeModuleRefs();
}

void BCProviderFromSrc::setBytecodeModuleRefs() {
  options_ = module_->getBytecodeOptions();

  functionCount_ = module_->getNumFunctions();

  globalFunctionIndex_ = module_->getGlobalFunctionIndex();

  stringKinds_ = module_->getStringKinds();
  identifierHashes_ = module_->getIdentifierHashes();
  stringCount_ = module_->getStringTable().size();
  stringStorage_ = module_->getStringStorage();

  bigIntStorage_ = module_->getBigIntStorage();
  bigIntTable_ = module_->getBigIntTable();

  regExpStorage_ = module_->getRegExpStorage();
  regExpTable_ = module_->getRegExpTable();

  literalValueBuffer_ = module_->getLiteralValueBuffer();
  objKeyBuffer_ = module_->getObjectKeyBuffer();
  objShapeTable_ = module_->getObjectShapeTable();

  numStringSwitchImmInstrs_ = module_->getNumStringSwitchImmInstrs();

  segmentID_ = module_->getSegmentID();
  cjsModuleTable_ = module_->getCJSModuleTable();
  cjsModuleTableStatic_ = module_->getCJSModuleTableStatic();

  functionSourceTable_ = module_->getFunctionSourceTable();

  debugInfo_ = &module_->getDebugInfo();
}

std::pair<std::unique_ptr<BCProviderFromSrc>, std::string>
BCProviderFromSrc::create(
    std::unique_ptr<Buffer> buffer,
    llvh::StringRef sourceURL,
    llvh::StringRef sourceMap,
    const CompileFlags &compileFlags,
    llvh::StringRef topLevelFunctionName,
    SourceErrorManager::DiagHandlerTy diagHandler,
    void *diagContext,
    const std::function<void(Module &)> &runOptimizationPasses,
    const BytecodeGenerationOptions &defaultBytecodeGenerationOptions) {
  assert(
      buffer->data()[buffer->size()] == 0 &&
      "The input buffer must be null terminated");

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

  CodeGenerationSettings codeGenOpts{};
  codeGenOpts.test262 = compileFlags.test262;
  codeGenOpts.enableTDZ = compileFlags.enableTDZ;

  OptimizationSettings optSettings;
  // If the optional value is not set, the parser will automatically detect
  // the 'use static builtin' directive and we will set it correctly.
  optSettings.staticBuiltins = compileFlags.staticBuiltins.hasValue()
      ? compileFlags.staticBuiltins.getValue()
      : false;
  optSettings.inlineMaxSize = compileFlags.inlineMaxSize;

  auto context = std::make_shared<Context>(std::move(codeGenOpts), optSettings);
  std::unique_ptr<SimpleDiagHandlerRAII> outputManager;
  if (diagHandler) {
    context->getSourceErrorManager().setDiagHandler(diagHandler, diagContext);
  } else {
    outputManager.reset(
        new SimpleDiagHandlerRAII(context->getSourceErrorManager()));
  }
  // If a custom diagHandler was provided, it will receive the details and we
  // just return the string "error" on failure.
  auto getErrorString = [&outputManager]() {
    return outputManager ? outputManager->getErrorString()
                         : std::string("error");
  };

  // To avoid frequent source buffer rescans, avoid emitting warnings about
  // undefined variables.
  context->getSourceErrorManager().setWarningStatus(
      Warning::UndefinedVariable, false);

  context->setStrictMode(compileFlags.strict);
  context->setEnableEval(true);
  context->setEnableES6BlockScoping(compileFlags.enableES6BlockScoping);
  context->setEnableAsyncGenerators(compileFlags.enableAsyncGenerators);
  if (compileFlags.enableTS) {
    context->setParseTS(true);
    context->setTransformTS(true);
  }
  context->setPreemptiveFunctionCompilationThreshold(
      compileFlags.preemptiveFunctionCompilationThreshold);
  context->setPreemptiveFileCompilationThreshold(
      compileFlags.preemptiveFileCompilationThreshold);

  if (compileFlags.lazy && !runOptimizationPasses) {
    context->setLazyCompilation(true);
  }

  context->setGeneratorEnabled(compileFlags.enableGenerator);
  context->setDebugInfoSetting(
      compileFlags.debug ? DebugInfoSetting::ALL : DebugInfoSetting::THROWING);
  context->setEmitAsyncBreakCheck(compileFlags.emitAsyncBreakCheck);

  // Populate the declFileList.
  DeclarationFileListTy declFileList;
  if (compileFlags.includeLibHermes) {
    auto libBuffer = llvh::MemoryBuffer::getMemBuffer(libhermes);
    parser::JSParser libParser(*context, std::move(libBuffer));
    auto libParsed = libParser.parse();
    assert(libParsed && "Libhermes failed to parse");
    libParser.registerMagicURLs();
    declFileList.push_back(libParsed.getValue());
  }

  bool isLargeFile =
      buffer->size() >= context->getPreemptiveFileCompilationThreshold();
  int fileBufId = context->getSourceErrorManager().addNewSourceBuffer(
      std::make_unique<HermesLLVMMemoryBuffer>(std::move(buffer), sourceURL));

  if (!sourceMap.empty()) {
    assert(sourceMap.back() == '\0' && "Must be null terminated");
    // Convert the buffer into a form the parser needs. Note that the incoming
    // buffer has the null terminator embedded at the end, whereas for the
    // MemoryBuffer we want it past-the-end, so we shrink it by one.
    llvh::MemoryBufferRef mbref(
        llvh::StringRef{sourceMap.data(), sourceMap.size() - 1},
        "<source map>");
    SimpleDiagHandler diag;
    SourceErrorManager sm;
    diag.installInto(sm);
    std::unique_ptr<SourceMap> parsedSM = SourceMapParser::parse(mbref, {}, sm);
    if (!parsedSM) {
      std::string msg = diag.haveErrors()
          ? "Error parsing source map: " + diag.getErrorString()
          : "Error parsing source map";
      if (diagHandler) {
        context->getSourceErrorManager().error(SMLoc{}, msg);
        return {nullptr, "error"};
      }
      return {nullptr, std::move(msg)};
    }
    auto sourceMapTranslator =
        std::make_shared<SourceMapTranslator>(context->getSourceErrorManager());
    context->getSourceErrorManager().setTranslator(sourceMapTranslator);
    sourceMapTranslator->addSourceMap(fileBufId, std::move(parsedSM));
  }

  auto parserMode = parser::FullParse;
  bool useStaticBuiltinDetected = false;
  if (context->isLazyCompilation() && isLargeFile) {
    auto preParser = parser::JSParser::preParseBuffer(*context, fileBufId);
    if (!preParser)
      return {nullptr, getErrorString()};
    useStaticBuiltinDetected = preParser->getUseStaticBuiltin();
    preParser->registerMagicURLs();
    parserMode = parser::LazyParse;
  }

  auto semCtx = std::make_shared<sema::SemContext>(*context);
  parser::JSParser parser(*context, fileBufId, parserMode);
  auto parsed = parser.parse();

  // If we are using lazy parse mode, we should have already detected the 'use
  // static builtin' directive and magic URLs in the pre-parsing stage.
  if (parsed && parserMode != parser::LazyParse) {
    useStaticBuiltinDetected = parser.getUseStaticBuiltin();
    parser.registerMagicURLs();
  }

  if (!parsed)
    return {nullptr, getErrorString()};

  ESTree::ProgramNode *program = llvh::cast_or_null<ESTree::ProgramNode>(
      hermes::transformASTForCompilation(*context, /* typed */ false, *parsed));

  if (!program ||
      !hermes::sema::resolveAST(*context, *semCtx, program, declFileList)) {
    return {nullptr, getErrorString()};
  }
  // The compiler flag is not set, automatically detect 'use static builtin'
  // from the source.
  if (!compileFlags.staticBuiltins) {
    context->setStaticBuiltinOptimization(useStaticBuiltinDetected);
  }

  auto opts = defaultBytecodeGenerationOptions;
  opts.format = compileFlags.format;
  opts.optimizationEnabled = !!runOptimizationPasses;
  opts.staticBuiltinsEnabled =
      context->getOptimizationSettings().staticBuiltins;
  opts.verifyIR = compileFlags.verifyIR;

  if (compileFlags.requireSingleFunction &&
      !isSingleFunctionExpression(program)) {
    if (diagHandler) {
      context->getSourceErrorManager().error(
          SMLoc{}, "Invalid function expression");
      return {nullptr, "error"};
    }
    return {nullptr, "Invalid function expression"};
  }

#ifdef HERMES_ENABLE_DIRECT_BCGEN
  const bool tryDirect = !runOptimizationPasses && !compileFlags.requireIR &&
      (compileFlags.directBCGen || !hasIRCompiler());

  if (tryDirect) {
    FileAndSourceMapIdCache debugIdCache{};
    auto BM = generateBytecodeModuleDirect(
        context, *semCtx, program, topLevelFunctionName, opts, debugIdCache);
    if (!BM || context->getSourceErrorManager().getErrorCount() > 0) {
      if (context->getSourceErrorManager().getErrorCount() > 0) {
        return {nullptr, getErrorString()};
      }
      if (diagHandler) {
        context->getSourceErrorManager().error(
            SMLoc{}, "Direct bytecode generation failed");
        return {nullptr, "error"};
      }
      return {nullptr, "Direct bytecode generation failed"};
    }
    bool keepCompilationData =
        context->getDebugInfoSetting() == DebugInfoSetting::ALL ||
        context->isLazyCompilation();
    auto result = createFromBytecodeModule(
        std::move(BM),
        CompilationData{
            opts,
            nullptr,
            keepCompilationData ? semCtx : nullptr,
            keepCompilationData ? context : nullptr,
            keepCompilationData ? program->getSourceRange() : SMRange{}});
    if (keepCompilationData) {
      result->getFileAndSourceMapIdCache() = std::move(debugIdCache);
    }
    return {std::move(result), std::string{}};
  }
#endif

  // Pass context by const ref so it stays alive until outputManager
  // (SimpleDiagHandlerRAII) is destroyed on return from create().
  return detail::createBCProviderFromSrcIR(
      context,
      semCtx,
      program,
      parsed.getValue()->getSourceRange(),
      topLevelFunctionName,
      opts,
      runOptimizationPasses,
      getErrorString);
}

} // namespace hbc
} // namespace hermes
