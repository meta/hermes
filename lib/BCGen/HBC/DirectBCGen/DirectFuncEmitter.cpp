/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "DirectFuncEmitter.h"

#include "hermes/BCGen/HBC/BytecodeFileFormat.h"
#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/Support/Conversions.h"
#include "hermes/VMLayouts/StackFrameLayout.h"

#include "llvh/ADT/SmallPtrSet.h"
#include "llvh/Support/Endian.h"
#include "llvh/Support/MathExtras.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace hermes {
namespace hbc {

namespace {

// Ensure sema::kMaxFunctionLoopDepth matches FunctionHeader's loopDepth field.
#define DECLARE_BITFIELD(_, storage, api_type, name, bits) \
  [[maybe_unused]] constexpr uint32_t f##name##Width = bits;
FUNC_HEADER_FIELDS(DECLARE_BITFIELD, DECLARE_BITFIELD)
#undef DECLARE_BITFIELD
static_assert(
    fLoopDepthWidth < 32 &&
        sema::kMaxFunctionLoopDepth == ((uint32_t{1} << fLoopDepthWidth) - 1),
    "sema::kMaxFunctionLoopDepth must match FunctionHeader loopDepth width");

/// Stripped function name constant matching BytecodeGenerator.h.
const char *const kDirectStrippedFunctionName = "function-name-stripped";

/// \return true if \p decl is a non-global user declaration that needs either
/// a VM register or an environment slot in its owning function.
bool isAllocatableLocalDecl(const sema::Decl *decl, const Keywords &kw) {
  if (decl->generic)
    return false;
  if (sema::Decl::isKindGlobal(decl->kind))
    return false;
  if (decl->special == sema::Decl::Special::Arguments)
    return false;
  if (sema::Decl::isKindPrivateName(decl->kind))
    return false;
  if (decl->kind == sema::Decl::Kind::TypedBuiltin)
    return false;
  if (decl->kind == sema::Decl::Kind::Parameter &&
      decl->name.getUnderlyingPointer() == kw.identThis)
    return false;
  return true;
}

/// \return true if \p scope has at least one allocatable local declaration.
bool scopeHasAllocatableDecls(
    const sema::LexicalScope *scope,
    const Keywords &kw) {
  if (!scope)
    return false;
  for (const sema::Decl *d : scope->decls) {
    if (isAllocatableLocalDecl(d, kw))
      return true;
  }
  return false;
}

/// \return true if \p decl must not be visible in the debugger.
bool isHiddenDecl(const sema::Decl *decl) {
  return decl->kind == sema::Decl::Kind::FunctionExprName ||
      decl->kind == sema::Decl::Kind::WithObject;
}

/// \return true if \p scope contains a FunctionExprName or the object of a
/// `with` statement. Both need a separate binding for each evaluation also in
/// ES5.
bool scopeNeedsBindingPerEvaluation(const sema::LexicalScope *scope) {
  if (!scope)
    return false;
  for (const sema::Decl *d : scope->decls) {
    if (isHiddenDecl(d))
      return true;
  }
  return false;
}

constexpr DirectNodeKindMask kClassLikeMask{
    ESTree::NodeKind::ClassDeclaration,
    ESTree::NodeKind::ClassExpression,
};

constexpr DirectNodeKindMask kLoopStatementMask{
    ESTree::NodeKind::WhileStatement,
    ESTree::NodeKind::DoWhileStatement,
    ESTree::NodeKind::ForStatement,
    ESTree::NodeKind::ForInStatement,
    ESTree::NodeKind::ForOfStatement,
};

constexpr DirectNodeKindMask kObjectExprMask{
    ESTree::NodeKind::ObjectExpression,
};

/// \return true if \p tree contains no nested function or class expression/
/// declaration (mirroring ESTreeIRGen::treeDoesNotCapture).
bool treeDoesNotCapture(ESTree::Node *tree) {
  if (!tree)
    return true;
  static constexpr DirectNodeKindMask kMayCaptureMask{
      ESTree::NodeKind::FunctionDeclaration,
      ESTree::NodeKind::FunctionExpression,
      ESTree::NodeKind::ArrowFunctionExpression,
      ESTree::NodeKind::ClassDeclaration,
      ESTree::NodeKind::ClassExpression,
  };
  bool mayCapture = false;
  walkDirectESTree(
      tree,
      kMayCaptureMask,
      [&](ESTree::Node *) -> bool {
        mayCapture = true;
        return false;
      },
      /* onLeave */ {},
      /* onDepthExceeded */ [&](ESTree::Node *) { mayCapture = true; },
      &mayCapture);
  return !mayCapture;
}

/// Collect all LexicalScopes belonging to the current function within \p tree
/// (stopping at nested FunctionLikeNode, StaticBlockNode, and nested class
/// field value boundaries, while still recording a named FunctionExpression's
/// outer name scope).
void collectSubtreeScopes(
    ESTree::Node *tree,
    llvh::SmallVectorImpl<sema::LexicalScope *> &out,
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded = {},
    const bool *stopFlag = nullptr) {
  if (!tree)
    return;
  static constexpr DirectNodeKindMask kSubtreeScopesMask{
      ESTree::NodeKind::FunctionExpression,
      ESTree::NodeKind::BlockStatement,
      ESTree::NodeKind::SwitchStatement,
      ESTree::NodeKind::CatchClause,
      ESTree::NodeKind::WithStatement,
      ESTree::NodeKind::WhileStatement,
      ESTree::NodeKind::DoWhileStatement,
      ESTree::NodeKind::ForStatement,
      ESTree::NodeKind::ForInStatement,
      ESTree::NodeKind::ForOfStatement,
  };
  auto record = [&](sema::LexicalScope *s) {
    if (s)
      out.push_back(s);
  };
  walkDirectExecutableAST(
      tree,
      kSubtreeScopesMask,
      [&](ESTree::Node *n) -> bool {
        switch (n->getKind()) {
          case ESTree::NodeKind::FunctionExpression:
            record(llvh::cast<ESTree::FunctionExpressionNode>(n)->getScope());
            return false;
          case ESTree::NodeKind::BlockStatement:
            record(llvh::cast<ESTree::BlockStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::SwitchStatement:
            record(llvh::cast<ESTree::SwitchStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::CatchClause:
            record(llvh::cast<ESTree::CatchClauseNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::WithStatement:
            record(llvh::cast<ESTree::WithStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::WhileStatement:
            record(llvh::cast<ESTree::WhileStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::DoWhileStatement:
            record(llvh::cast<ESTree::DoWhileStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::ForStatement:
            record(llvh::cast<ESTree::ForStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::ForInStatement:
            record(llvh::cast<ESTree::ForInStatementNode>(n)->getScope());
            return true;
          case ESTree::NodeKind::ForOfStatement:
            record(llvh::cast<ESTree::ForOfStatementNode>(n)->getScope());
            return true;
          default:
            return true;
        }
      },
      /* onLeave */ {},
      onDepthExceeded,
      stopFlag);
}

/// \return true if \p obj has any ES6 method or accessor requiring a
/// materialized hidden `homeObject` slot in its enclosing Environment.
bool objectNeedsHomeObject(
    const ESTree::ObjectExpressionNode *obj,
    const Keywords &kw,
    bool debugMode) {
  for (const ESTree::Node &p : obj->_properties) {
    if (auto *prop = llvh::dyn_cast<ESTree::PropertyNode>(&p)) {
      if (prop->_method || prop->_kind == kw.identGet ||
          prop->_kind == kw.identSet) {
        if (debugMode) {
          return true;
        }
        if (auto *fn = llvh::dyn_cast_or_null<ESTree::FunctionLikeNode>(
                prop->_value)) {
          auto *blk = ESTree::getBlockStatement(fn);
          const sema::FunctionInfo *fnInfo = fn->getSemInfo();
          if ((blk && blk->isLazyFunctionBody) ||
              (fnInfo &&
               (fnInfo->containsArrowFunctions || fnInfo->hasLazyChildren ||
                fnInfo->usesSuper))) {
            return true;
          }
        }
      }
    }
  }
  return false;
}

/// Collect all ObjectExpressionNodes requiring a hidden `homeObject` slot
/// within \p tree (stopping at nested execution boundaries).
void collectSubtreeHomeObjs(
    ESTree::Node *tree,
    const Keywords &kw,
    bool debugMode,
    llvh::SmallVectorImpl<const ESTree::ObjectExpressionNode *> &out,
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded = {},
    const bool *stopFlag = nullptr) {
  if (!tree)
    return;
  walkDirectExecutableAST(
      tree,
      kObjectExprMask,
      [&](ESTree::Node *n) -> bool {
        if (auto *obj = llvh::dyn_cast<ESTree::ObjectExpressionNode>(n)) {
          if (objectNeedsHomeObject(obj, kw, debugMode)) {
            out.push_back(obj);
          }
        }
        return true;
      },
      /* onLeave */ {},
      onDepthExceeded,
      stopFlag);
}

/// \return the ProhibitInvoke flag matching IR Function::getProhibitInvoke().
ProhibitInvoke computeDirectProhibitInvoke(
    DirectFuncKind kind,
    ESTree::FunctionLikeNode *funcNode,
    const sema::FunctionInfo *semInfo,
    bool isArrowLike) {
  if (semInfo->constructorKind == sema::FunctionInfo::ConstructorKind::Base ||
      semInfo->constructorKind ==
          sema::FunctionInfo::ConstructorKind::Derived) {
    return ProhibitInvoke::Call;
  }
  if (kind != DirectFuncKind::Regular) {
    return ProhibitInvoke::None;
  }
  if (ESTree::isGenerator(funcNode) || ESTree::isAsync(funcNode) ||
      isArrowLike || funcNode->isMethodDefinition) {
    return ProhibitInvoke::Construct;
  }
  return ProhibitInvoke::None;
}

/// \return the effective source range for \p fn, using the enclosing
/// PropertyNode or MethodDefinitionNode range when present (matching
/// ESTreeIRGen's getFunctionRange).
SMRange getDirectFunctionRange(
    ESTree::FunctionLikeNode *fn,
    const ESTree::Node *parentNode) {
  if (llvh::dyn_cast_or_null<ESTree::MethodDefinitionNode>(parentNode) ||
      llvh::dyn_cast_or_null<ESTree::PropertyNode>(parentNode)) {
    return parentNode->getSourceRange();
  }
  return fn->getSourceRange();
}

/// \return the NodeKind used by JSParser::parseLazyFunction to re-parse \p fn
/// (matching ESTreeIRGen-func.cpp:1454-1467).
ESTree::NodeKind getDirectLazyFunctionKind(
    ESTree::FunctionLikeNode *fn,
    const ESTree::Node *parentNode) {
  if (llvh::dyn_cast_or_null<ESTree::MethodDefinitionNode>(parentNode)) {
    return ESTree::NodeKind::MethodDefinition;
  }
  if (fn->isMethodDefinition) {
    return ESTree::NodeKind::Property;
  }
  return fn->getKind();
}

/// \return expected formal argument count including `this` (for
/// FunctionHeader::ParamCount).
uint32_t countExpectedParamsIncludingThis(
    ESTree::FunctionLikeNode *funcNode,
    const Keywords &kw,
    bool isGlobalProgram) {
  uint32_t count = 1;
  if (!isGlobalProgram && funcNode) {
    for (ESTree::Node &param : ESTree::getParams(funcNode)) {
      if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(&param)) {
        if (idNode->_name == kw.identThis)
          continue;
      }
      if (llvh::isa<ESTree::AssignmentPatternNode>(param) ||
          llvh::isa<ESTree::RestElementNode>(param)) {
        break;
      }
      ++count;
    }
  }
  return count;
}

/// \return the FuncKind header flag matching IR Function::getKind().
/// Async takes precedence over generator (matching ESTreeIRGen-func.cpp:104-110
/// and :143-151 for lazy async-generator stubs and residual untransformed
/// `_async && _generator` nodes).
FuncKind computeDirectFuncKind(ESTree::FunctionLikeNode *funcNode) {
  if (!funcNode)
    return FuncKind::Normal;
  if (ESTree::isAsync(funcNode))
    return FuncKind::Async;
  if (ESTree::isGenerator(funcNode))
    return FuncKind::Generator;
  return FuncKind::Normal;
}

/// Encode a numeric constant into \p gen at short register \p dst, checking
/// `!(val == 0.0 && std::signbit(val))` before selecting LoadConstZero or
/// integer encodings so -0.0 ALWAYS emits LoadConstDouble(-0.0).
void emitLoadConstNumberToGen(
    BytecodeInstructionGenerator &gen,
    uint8_t dst,
    double val) {
  if (!(val == 0.0 && std::signbit(val))) {
    if (val == 0.0) {
      gen.emitLoadConstZero(dst);
      return;
    }
    if (val >= static_cast<double>(std::numeric_limits<int32_t>::min()) &&
        val <= static_cast<double>(std::numeric_limits<int32_t>::max())) {
      int32_t ival = static_cast<int32_t>(val);
      if (static_cast<double>(ival) == val) {
        if (ival >= 0 && ival <= UINT8_MAX) {
          gen.emitLoadConstUInt8(dst, static_cast<uint8_t>(ival));
        } else {
          gen.emitLoadConstInt(dst, ival);
        }
        return;
      }
    }
  }
  gen.emitLoadConstDoubleDirect(dst, val);
}

} // namespace

DirectFuncEmitter::DirectFuncEmitter(
    DirectModuleContext &modCtx,
    const DirectPendingFunc &pending,
    const GeneratorLayout *genLayout,
    DirectBatchTransaction::StagedFunctionDebugData *deferredDebugData)
    : modCtx_(modCtx),
      context_(modCtx.context),
      semCtx_(modCtx.semCtx),
      kw_(modCtx.semCtx.kw),
      funcID_(pending.funcID),
      funcKind_(pending.kind),
      genRole_(pending.genRole),
      genLayout_(genLayout),
      deferredDebugData_(deferredDebugData),
      funcNode_(pending.funcNode),
      parentNode_(pending.parentNode),
      overrideSourceRange_(pending.overrideSourceRange),
      classNode_(pending.classNode),
      staticBlockNode_(pending.staticBlockNode),
      classMeta_(pending.classMeta),
      semInfo_(
          pending.kind == DirectFuncKind::Regular
              ? pending.funcNode->getSemInfo()
              : pending.syntheticSemInfo),
      originalName_(
          pending.kind == DirectFuncKind::Regular ? pending.originalName
                                                  : pending.syntheticName),
      className_(pending.className),
      incomingEnvDepth_(pending.incomingEnvDepth),
      parentDirectScopeID_(pending.parentDirectScopeID),
      parentScopeTable_(pending.parentScopeTable),
      curCapturedState_(pending.incomingCapturedState),
      isGlobalProgram_(pending.isGlobalProgram),
      isEval_(pending.isEval),
      isArrowLike_(
          pending.kind == DirectFuncKind::Regular
              ? (semInfo_->arrow || pending.isEvalArrow)
              : false),
      strictMode_(
          pending.kind == DirectFuncKind::Regular
              ? (pending.funcNode->strictness != ESTree::Strictness::NotSet
                     ? ESTree::isStrict(pending.funcNode->strictness)
                     : semInfo_->strict)
              : true),
      debugSetting_(modCtx.context.getDebugInfoSetting()),
      debugMode_(debugSetting_ == DebugInfoSetting::ALL),
      emitAsyncBreakCheck_(
          debugMode_ || modCtx.context.getEmitAsyncBreakCheck()),
      enableTDZ_(modCtx.context.getCodeGenerationSettings().enableTDZ) {
  assert(semInfo_ && "DirectFuncEmitter requires valid FunctionInfo");
}

DirectLabel::~DirectLabel() = default;

DirectFuncEmitter::~DirectFuncEmitter() = default;

DirectFuncEmitter::SurroundingTry::SurroundingTry() = default;
DirectFuncEmitter::SurroundingTry::~SurroundingTry() = default;

SMRange DirectFuncEmitter::getFuncSourceRange() const {
  if (overrideSourceRange_.isValid())
    return overrideSourceRange_;
  switch (funcKind_) {
    case DirectFuncKind::Regular:
      return getDirectFunctionRange(funcNode_, parentNode_);
    case DirectFuncKind::ImplicitConstructor:
    case DirectFuncKind::InstanceElementsInit:
    case DirectFuncKind::StaticElementsInit:
      return classNode_->getSourceRange();
    case DirectFuncKind::StaticBlock:
      return staticBlockNode_->getSourceRange();
  }
  llvm_unreachable("invalid DirectFuncKind");
}

std::unique_ptr<BytecodeFunction> DirectFuncEmitter::buildLazyStubFunction(
    DirectModuleContext &modCtx,
    const DirectPendingFunc &pending) {
  ESTree::FunctionLikeNode *fn = pending.funcNode;
  sema::FunctionInfo *info = fn->getSemInfo();
  auto *bodyBlock = ESTree::getBlockStatement(fn);
  assert(
      bodyBlock && bodyBlock->isLazyFunctionBody &&
      "buildLazyStubFunction requires isLazyFunctionBody");

  uint32_t nameID = 0;
  if (modCtx.options.stripFunctionNames) {
    nameID = modCtx.getOrAddIdentifierID(kDirectStrippedFunctionName);
  } else if (pending.originalName.isValid()) {
    nameID =
        modCtx.getOrAddStringID(pending.originalName.getUnderlyingPointer());
  } else {
    nameID = modCtx.getOrAddStringID(llvh::StringRef(""));
  }

  const bool strict = fn->strictness != ESTree::Strictness::NotSet
      ? ESTree::isStrict(fn->strictness)
      : info->strict;

  // Lazy-stub FunctionHeader: FrameSize = 0, BytecodeSizeInBytes = 0,
  // matching BytecodeGenerator.cpp:99-105.
  FunctionHeader header{/* bytecodeSize */ 0,
                        countExpectedParamsIncludingThis(
                            fn, modCtx.semCtx.kw, /* isGlobalProgram */ false),
                        /* loopDepth */ 0,
                        /* frameSize */ 0,
                        /* numberRegCount */ 0,
                        /* nonPtrRegCount */ 0,
                        nameID,
                        /* readCacheSize */ 0,
                        /* writeCacheSize */ 0,
                        /* privateNameCacheSize */ 0};
  header.flags.setProhibitInvoke(
      static_cast<uint8_t>(computeDirectProhibitInvoke(
          DirectFuncKind::Regular, fn, info, info->arrow)));
  header.flags.setKind(static_cast<uint8_t>(computeDirectFuncKind(fn)));
  header.flags.setStrictMode(strict);
  header.flags.setHasExceptionHandler(false);

  const SMRange funcRange = getDirectFunctionRange(fn, pending.parentNode);
  modCtx.recordFunctionSource(
      pending.funcID, fn, funcRange, /* isGlobalProgram */ false);

  auto bcFunc = std::make_unique<BytecodeFunction>(
      std::vector<opcode_atom_t>{},
      std::move(header),
      std::vector<HBCExceptionHandlerInfo>{});

  auto meta = std::make_unique<DirectFunctionMeta>();
  meta->kind = DirectFunctionMeta::Kind::Lazy;
  meta->sourceRange = funcRange;
  meta->semInfo = info;
  meta->bufferId = bodyBlock->bufferId;
  meta->nodeKind = getDirectLazyFunctionKind(fn, pending.parentNode);
  meta->strictMode = strict;
  meta->paramYield = bodyBlock->paramYield;
  meta->paramAwait = bodyBlock->paramAwait;
  meta->incomingEnvDepth = pending.incomingEnvDepth;
  meta->parentDirectScopeID = pending.parentDirectScopeID;
  meta->parentScopeTable = pending.parentScopeTable;
  meta->originalName = pending.originalName;
  meta->capturedState = pending.incomingCapturedState;
  meta->isArrow = info->arrow;
  meta->hasSuperBinding =
      pending.incomingCapturedState.homeObjectSlot.isValid();
  bcFunc->setDirectMeta(std::move(meta));
  return bcFunc;
}

std::unique_ptr<BytecodeFunction> DirectFuncEmitter::emit() {
  // Run O(|decls|) scope/environment pre-pass ONCE so DirectScopeTable rows
  // and ScopeEntry IDs are never duplicated on wide-mode retry.
  std::unique_ptr<GeneratorLayout> ownedGenLayout;
  std::unique_ptr<DirectBatchTransaction::StagedFunctionDebugData>
      innerDebugData;

  if (LLVM_UNLIKELY(isAnyGeneratorOuter())) {
    if (!prepareGeneratorOuter(ownedGenLayout, innerDebugData))
      return nullptr;
  } else if (LLVM_UNLIKELY(isGeneratorInner())) {
    assert(genLayout_ && "GeneratorInner requires non-null GeneratorLayout");
    materializeRoot_ = true;
    rootDirectScopeID_ = genLayout_->genScopeID;
    rootEnvSize_ = genLayout_->fixedEnvSize;
    ownsArgumentsSlot_ = false;
  } else {
    if (!prepassEnvScopes())
      return nullptr;
  }

  // Attempt normal mode first unless fixed locals already exceed the upfront
  // wide-mode threshold (> 220).
  resetForAttempt(/* wide */ false);
  assignFixedRegisters();
  if (fixedLocalEnd_ > kWideModeUpfrontLocalCap) {
    resetForAttempt(/* wide */ true);
    assignFixedRegisters();
  }

  // Snapshot append-only literal buffers and shape table before a normal-mode
  // attempt so a normal->wide retry leaves zero dead entries behind.
  BytecodeModule::LiteralBufferSnapshot litSnap =
      modCtx_.bm.snapshotLiteralBuffers();

  emitFunctionBody();

  // On first register index 256 (maxBodyReg > 256) in normal mode, discard
  // function-local buffers, restore literal buffers, reuse compiledChildIDs_,
  // and re-emit ONLY this function in wide mode.
  if (!wideMode_ && hitWideModeLimit_) {
    if (isAnyGeneratorOuter()) {
      recordDirectOuterWideRetry();
    } else if (isGeneratorInner()) {
      recordDirectInnerWideRetry();
    } else {
      recordDirectOrdinaryWideRetry();
    }
    modCtx_.bm.restoreLiteralBuffers(litSnap);
    resetForAttempt(/* wide */ true);
    assignFixedRegisters();
    emitFunctionBody();
    assert(!hitWideModeLimit_ && "wideMode_ cannot hit wide-mode limit");
  }

  flushStagedDiagnostics();

  uint32_t frameSize = 0;
  uint32_t bytecodeSize = 0;
  if (!finalizeBytecode(frameSize, bytecodeSize))
    return nullptr;

  FunctionHeader header = buildFunctionHeader(frameSize, bytecodeSize);
  const SMRange funcRange = getFuncSourceRange();
  if (funcKind_ == DirectFuncKind::Regular && !isGeneratorInner()) {
    modCtx_.recordFunctionSource(
        funcID_, funcNode_, funcRange, isGlobalProgram_);
  }

  if (!debugLocations_.empty()) {
    DirectBatchTransaction::StagedFunctionDebugData dbgData{};
    dbgData.funcID = funcID_;
    dbgData.startLoc = funcRange.Start;
    dbgData.locations.assign(debugLocations_.begin(), debugLocations_.end());
    if (deferredDebugData_) {
      *deferredDebugData_ = std::move(dbgData);
    } else {
      modCtx_.tx.stagedDebugData.push_back(std::move(dbgData));
    }
  }
  // Stage inner's debug data strictly AFTER outer's so outerFuncID <
  // innerFuncID order is preserved in DebugInfo (header-line breakpoints bind
  // to outer's prologue, never to inner's cold blocks).
  if (LLVM_UNLIKELY(innerDebugData != nullptr)) {
    modCtx_.tx.stagedDebugData.push_back(std::move(*innerDebugData));
  }

  auto bcFunc = std::make_unique<BytecodeFunction>(
      bcGen_.acquireBytecode(),
      std::move(header),
      std::move(exceptionHandlers_));

  if (debugMode_) {
    auto meta = std::make_unique<DirectFunctionMeta>();
    meta->kind = DirectFunctionMeta::Kind::CompiledEval;
    meta->sourceRange = funcRange;
    meta->semInfo = semInfo_;
    meta->strictMode = strictMode_;
    meta->incomingEnvDepth = incomingEnvDepth_;
    meta->parentDirectScopeID = parentDirectScopeID_;
    meta->parentScopeTable = parentScopeTable_;
    meta->originalName = originalName_;
    meta->isArrow = isArrowLike_;
    meta->hasSuperBinding = curCapturedState_.homeObjectSlot.isValid();

    // Persist thisSlot & newTargetSlot when `isArrow || isNestedInClassCons`
    // (matching ESTreeIRGen-func.cpp:1579-1583 verbatim — Debugger.cpp
    // evaluates inside all JSClass constructors as an arrow). Ordinary
    // non-arrow functions leave them invalid so evalInFrame reads the incoming
    // frame's `this` and `new.target`.
    const sema::FunctionInfo *nearestNonArrow =
        semCtx_.nearestNonArrow(semInfo_);
    const bool isNestedInClassCons = nearestNonArrow &&
        nearestNonArrow->constructorKind !=
            sema::FunctionInfo::ConstructorKind::None;
    const bool shouldCaptureThisAndNewTarget =
        isArrowLike_ || isNestedInClassCons || isGeneratorInner();

    DirectCapturedState evalCaptured{};
    if (shouldCaptureThisAndNewTarget) {
      evalCaptured.thisSlot = curCapturedState_.thisSlot;
      evalCaptured.newTargetSlot = curCapturedState_.newTargetSlot;
    }
    if (isArrowLike_ || isGeneratorInner()) {
      evalCaptured.argumentsSlot = curCapturedState_.argumentsSlot;
    }
    evalCaptured.homeObjectSlot = curCapturedState_.homeObjectSlot;
    evalCaptured.clsConstructorSlot = curCapturedState_.clsConstructorSlot;
    evalCaptured.clsInstElemInitSlot = curCapturedState_.clsInstElemInitSlot;
    meta->capturedState = evalCaptured;
    bcFunc->setDirectMeta(std::move(meta));
  }

  return bcFunc;
}

void DirectFuncEmitter::emitFunctionBody() {
  switch (funcKind_) {
    case DirectFuncKind::Regular: {
      if (LLVM_UNLIKELY(isAnyGeneratorOuter())) {
        emitGeneratorOrAsyncOuterBody();
        return;
      }
      if (LLVM_UNLIKELY(isGeneratorInner())) {
        emitGeneratorInnerBody();
        return;
      }

      emitPrologue();
      if (hitWideModeLimit_)
        return;

      if (auto *prog = llvh::dyn_cast<ESTree::ProgramNode>(funcNode_)) {
        for (ESTree::Node &stmt : prog->_body) {
          genStatement(&stmt);
          if (hitWideModeLimit_)
            return;
        }
      } else if (auto *block = ESTree::getBlockStatement(funcNode_)) {
        for (ESTree::Node &stmt : block->_body) {
          genStatement(&stmt);
          if (hitWideModeLimit_)
            return;
        }
      } else if (
          auto *af =
              llvh::dyn_cast<ESTree::ArrowFunctionExpressionNode>(funcNode_)) {
        // Fallback if an expression-body arrow was not rewritten to a block.
        ExprVal res = genExpr(af->_body);
        if (hitWideModeLimit_)
          return;
        bool resIsTemp = false;
        uint32_t resReg = materializeToReg(res, resIsTemp);
        emitRet(resReg);
        if (resIsTemp)
          freeTemp(resReg);
        blockTerminated_ = true;
      }

      emitEpilogue();
      return;
    }
    case DirectFuncKind::ImplicitConstructor:
      emitImplicitConstructorBody();
      return;
    case DirectFuncKind::InstanceElementsInit:
      emitInstanceElementsInitBody();
      return;
    case DirectFuncKind::StaticElementsInit:
      emitStaticElementsInitBody();
      return;
    case DirectFuncKind::StaticBlock:
      emitStaticBlockBody();
      return;
  }
  llvm_unreachable("invalid DirectFuncKind");
}

void DirectFuncEmitter::emitImplicitConstructorBody() {
  emitPrologue();
  if (hitWideModeLimit_)
    return;

  if (semInfo_->constructorKind ==
      sema::FunctionInfo::ConstructorKind::Derived) {
    // Derived implicit constructor:
    //   callee = LoadParentNoTraps(load(clsConstructorSlot))
    //   nt = GetNewTarget()
    //   createdThis = CreateThisForSuper(callee, nt)
    //   res = HermesBuiltin_applyArguments(callee, createdThis, nt)
    //   store res -> thisSlot
    //   if (clsInstElemInitSlot.isValid()) Call1(instElemInitFunc, res)
    //   return res
    assert(
        curCapturedState_.clsConstructorSlot.isValid() &&
        "derived implicit constructor requires clsConstructorSlot");
    bool ctorEnvIsTemp = false;
    uint32_t ctorEnvReg = loadEnvRegForDepth(
        curCapturedState_.clsConstructorSlot.envDepth, ctorEnvIsTemp);
    uint32_t ctorReg = allocTemp();
    emitLoadFromEnv(
        ctorReg, ctorEnvReg, curCapturedState_.clsConstructorSlot.slot);
    if (ctorEnvIsTemp)
      freeTemp(ctorEnvReg);

    uint32_t calleeReg = allocTemp();
    emitLoadParentNoTraps(calleeReg, ctorReg);
    freeTemp(ctorReg);

    uint32_t ntReg = allocTemp();
    emitGetNewTarget(ntReg);

    uint32_t createdThis = allocTemp();
    emitCreateThisForSuper(createdThis, calleeReg, ntReg);

    uint32_t resReg = allocTemp();
    uint32_t applyArgs[3] = {calleeReg, createdThis, ntReg};
    emitBuiltinCall(
        resReg, BuiltinMethod::HermesBuiltin_applyArguments, applyArgs);

    freeTemp(createdThis);
    freeTemp(ntReg);
    freeTemp(calleeReg);

    assert(
        curCapturedState_.thisSlot.isValid() && materializeRoot_ &&
        curCapturedState_.thisSlot.envDepth == incomingEnvDepth_ + 1 &&
        "derived implicit constructor must own thisSlot in root env");
    emitStoreToEnv(rootEnvReg_, curCapturedState_.thisSlot.slot, resReg);

    if (curCapturedState_.clsInstElemInitSlot.isValid()) {
      emitCallInstanceElementsInit(resReg);
    }

    {
      SMLoc endLoc =
          SourceErrorManager::convertEndToLocation(getFuncSourceRange());
      ScopedLocChange slc(curLoc_, endLoc.isValid() ? endLoc : curLoc_);
      emitRet(resReg);
    }
    freeTemp(resReg);
    return;
  }

  // Base implicit constructor: emitPrologue() already created `this`, stored
  // it into `thisSlot`, and invoked `instElemInitFunc` if present; emitEpilogue
  // loads and returns `thisSlot`.
  emitEpilogue();
}

void DirectFuncEmitter::emitCallInstanceElementsInit(uint32_t thisReg) {
  if (!curCapturedState_.clsInstElemInitSlot.isValid())
    return;
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(
      curCapturedState_.clsInstElemInitSlot.envDepth, envIsTemp);
  uint32_t fnReg = allocTemp();
  emitLoadFromEnv(fnReg, envReg, curCapturedState_.clsInstElemInitSlot.slot);
  if (envIsTemp)
    freeTemp(envReg);
  uint32_t retTmp = allocTemp();
  emitCallSequenceVals(retTmp, fnReg, thisReg, {});
  freeTemp(retTmp);
  freeTemp(fnReg);
}

void DirectFuncEmitter::emitConstructorReturn(
    uint32_t retReg,
    bool isUndefinedConst,
    bool isReturningThis) {
  assert(
      semInfo_->constructorKind != sema::FunctionInfo::ConstructorKind::None &&
      "emitConstructorReturn requires a class constructor");
  assert(
      curCapturedState_.thisSlot.isValid() &&
      "class constructor must have thisSlot");

  if (isReturningThis) {
    emitRet(retReg);
    return;
  }

  auto loadThisSlotToTemp = [this]() -> uint32_t {
    bool envIsTemp = false;
    uint32_t envReg =
        loadEnvRegForDepth(curCapturedState_.thisSlot.envDepth, envIsTemp);
    uint32_t thisTmp = allocTemp();
    emitLoadFromEnv(thisTmp, envReg, curCapturedState_.thisSlot.slot);
    if (envIsTemp)
      freeTemp(envReg);
    return thisTmp;
  };

  if (semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::Base) {
    uint32_t thisTmp = loadThisSlotToTemp();
    if (isUndefinedConst) {
      emitRet(thisTmp);
      freeTemp(thisTmp);
      return;
    }
    uint32_t resTmp = allocTemp();
    emitSelectObject(resTmp, thisTmp, retReg);
    emitRet(resTmp);
    freeTemp(resTmp);
    freeTemp(thisTmp);
    return;
  }

  // Derived constructor return semantics (ESTreeIRGen-legacy-class.cpp:776).
  auto emitReturnCheckedThis = [this, &loadThisSlotToTemp]() {
    uint32_t thisTmp = loadThisSlotToTemp();
    emitThrowIfEmpty(thisTmp, thisTmp);
    emitRet(thisTmp);
    freeTemp(thisTmp);
  };

  if (isUndefinedConst) {
    emitReturnCheckedThis();
    return;
  }

  DirectLabel retObjLabel;
  DirectLabel retUndefLabel;
  const uint16_t objOrFuncMask =
      TypeOfIsTypes{}.withObject(true).withFunction(true).getRaw();
  emitJmpTypeOfIsTo(retObjLabel, retReg, objOrFuncMask);

  bool undefIsTemp = false;
  uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
  emitCondJmp2(
      JStrictEqualOp, JStrictEqualLongOp, retUndefLabel, retReg, undefReg);
  if (undefIsTemp)
    freeTemp(undefReg);

  emitThrowTypeError(
      "Derived constructors may only return an object or undefined.");

  bindLabel(retUndefLabel);
  emitReturnCheckedThis();

  bindLabel(retObjLabel);
  emitRet(retReg);
}

void DirectFuncEmitter::resetForAttempt(bool wide) {
  bcGen_.reset();
  wideMode_ = wide;
  hitWideModeLimit_ = false;
  encodingOverflow_ = false;

  scratchEnd_ = wide ? 5 : 0;
  widePrologueStart_ = 0;
  widePrologueLimit_ = 0;
  widePrologueNext_ = 0;
  wideShortTempStart_ = 0;
  wideShortTempEnd_ = 0;
  localStart_ = 0;
  fixedLocalEnd_ = 0;
  nextReg_ = 0;
  maxCallArgs_ = 0;
  shortFreeTemps_.clear();
  freeTempRegs_.clear();

  argsReg_ = kInvalidReg;
  rootEnvReg_ = kInvalidReg;
  thisReg_ = kInvalidReg;
  globalReturnReg_ = kInvalidReg;

  globalObjReg_ = kInvalidReg;
  parentEnvCache_.clear();
  parentEnvPrologue_.clear();
  constCache_.clear();
  constSeenOnce_.clear();
  constPrologueEntries_.clear();
  curLoopDepth_ = 0;
#ifndef NDEBUG
  prologueRegs_.clear();
  debugWrittenRegs_.clear();
#endif

  curEnvDepth_ = 0;
  curEnvReg_ = kInvalidReg;
  curDirectScopeID_ = kInvalidDirectScopeID;
  curLexScope_ = nullptr;
  envStack_.clear();

  labels_.assign(semInfo_->numLabels, GotoLabel{});
  surroundingTry_ = nullptr;
  curTdzState_.clear();
  blockTerminated_ = false;
  lastTerminatedPC_ = UINT32_MAX;

  callArgFixups_.clear();
  uintSwitches_.clear();
  stringSwitches_.clear();
  nextReadCacheIdx_ = 0;
  nextWriteCacheIdx_ = 0;
  nextPrivateNameCacheIdx_ = 0;
  rawExceptionHandlers_.clear();
  exceptionHandlers_.clear();
  debugLocations_.clear();
  curLoc_ = {};
  statementCount_ = 0;
  hasEmittedDebugLoc_ = false;
  lastLocWasValid_ = false;
  hasRootEnvPublished_ = false;
  stagedDiags_.clear();
  assignRecursionDepth_ = 0;
  inDeadBranch_ = false;

  actionReg_ = kInvalidReg;
  valueReg_ = kInvalidReg;
  genScratchReg_ = kInvalidReg;
  maxSpillSlots_ = 0;
  inSyntheticGenCode_ = false;
  if (LLVM_UNLIKELY(isGeneratorInner())) {
    resetGenState();
  }
}

void DirectFuncEmitter::stageDiag(
    SourceErrorManager::DiagKind kind,
    SMLoc loc,
    SMRange range,
    const llvh::Twine &msg,
    Warning warnCat,
    bool hasWarnCat) {
  stagedDiags_.push_back(
      StagedDiag{kind, loc, range, msg.str(), warnCat, hasWarnCat});
}

void DirectFuncEmitter::flushStagedDiagnostics() {
  auto &sm = context_.getSourceErrorManager();
  for (const StagedDiag &d : stagedDiags_) {
    if (d.hasWarnCat) {
      sm.message(
          d.kind, d.loc, d.range, d.msg, d.warnCat, Subsystem::Unspecified);
    } else {
      sm.message(d.kind, d.loc, d.range, d.msg, Subsystem::Unspecified);
    }
  }
  stagedDiags_.clear();
}

void DirectFuncEmitter::walkCurrentFuncExecutableAST(
    const DirectNodeKindMask &interestMask,
    llvh::function_ref<bool(ESTree::Node *)> onEnter,
    llvh::function_ref<void(ESTree::Node *)> onLeave,
    llvh::function_ref<void(ESTree::Node *)> onDepthExceeded,
    const bool *stopFlag) const {
  auto walk = [&](ESTree::Node *n) {
    walkDirectExecutableAST(
        n, interestMask, onEnter, onLeave, onDepthExceeded, stopFlag);
  };
  switch (funcKind_) {
    case DirectFuncKind::Regular:
      if (!llvh::isa<ESTree::ProgramNode>(funcNode_)) {
        for (ESTree::Node &param : ESTree::getParams(funcNode_)) {
          walk(&param);
        }
      }
      if (auto *prog = llvh::dyn_cast<ESTree::ProgramNode>(funcNode_)) {
        for (ESTree::Node &stmt : prog->_body) {
          walk(&stmt);
        }
      } else if (auto *block = ESTree::getBlockStatement(funcNode_)) {
        for (ESTree::Node &stmt : block->_body) {
          walk(&stmt);
        }
      } else if (
          auto *af =
              llvh::dyn_cast<ESTree::ArrowFunctionExpressionNode>(funcNode_)) {
        if (af->_body) {
          walk(af->_body);
        }
      }
      return;
    case DirectFuncKind::ImplicitConstructor:
      // No user AST to traverse.
      return;
    case DirectFuncKind::InstanceElementsInit:
    case DirectFuncKind::StaticElementsInit: {
      const bool wantStatic = (funcKind_ == DirectFuncKind::StaticElementsInit);
      ESTree::ClassBodyNode *body = ESTree::getClassBody(classNode_);
      assert(body && "ClassLikeNode must have a ClassBodyNode");
      for (ESTree::Node &elem : body->_body) {
        if (auto *prop = llvh::dyn_cast<ESTree::ClassPropertyNode>(&elem)) {
          if (prop->_static == wantStatic && prop->_value) {
            walk(prop->_value);
          }
        } else if (
            auto *privProp =
                llvh::dyn_cast<ESTree::ClassPrivatePropertyNode>(&elem)) {
          if (privProp->_static == wantStatic && privProp->_value) {
            walk(privProp->_value);
          }
        }
      }
      return;
    }
    case DirectFuncKind::StaticBlock:
      assert(staticBlockNode_ && "StaticBlock must have staticBlockNode_");
      for (ESTree::Node &stmt : staticBlockNode_->_body) {
        walk(&stmt);
      }
      return;
  }
  llvm_unreachable("invalid DirectFuncKind");
}

void DirectFuncEmitter::reportPrepassDepthError(ESTree::Node *node) {
  SMLoc loc = node ? node->getStartLoc() : getFuncSourceRange().Start;
  context_.getSourceErrorManager().error(
      loc, "Too many nested expressions/statements/declarations");
}

bool DirectFuncEmitter::prepassEnvScopes() {
  const auto &scopes = semInfo_->getScopes();
  bool prepassFailed = false;
  auto onDepthExceeded = [&](ESTree::Node *n) {
    if (!prepassFailed) {
      prepassFailed = true;
      reportPrepassDepthError(n);
    }
  };

  // Discover all ClassLikeNodes in this function's executable AST BEFORE
  // loop/root allocation and assignFixedRegisters() so every class scope is
  // claimed in `scopeOwner_` (never duplicated into
  // S_root, a loop env, or fixed local registers).
  bool hasClasses = false;
  walkCurrentFuncExecutableAST(
      kClassLikeMask,
      [&](ESTree::Node *n) -> bool {
        if (auto *cls = llvh::dyn_cast<ESTree::ClassLikeNode>(n)) {
          hasClasses = true;
          if (sema::LexicalScope *cs = cls->getScope()) {
            scopeOwner_[cs] = cls;
          }
        }
        return true;
      },
      /* onLeave */ {},
      onDepthExceeded,
      &prepassFailed);
  if (prepassFailed)
    return false;

  // Discover loops needing per-iteration Environments: capturing ES6
  // block-scoped loops and loops containing ObjectExpressionNodes that require
  // a per-iteration hidden `homeObject` slot (post-order claim, then pre-order
  // parent-before-child ScopeEntry allocation).
  llvh::DenseMap<const ESTree::Node *, LoopEnvKind> loopKinds;
  llvh::DenseMap<const ESTree::Node *, const ESTree::Node *> loopParent;

  {
    const bool es6BlockScoping = context_.getEnableES6BlockScoping();
    auto scopeNeedsEnv =
        [this, es6BlockScoping](const sema::LexicalScope *s) -> bool {
      // ES5 still requires a per-evaluation lexical binding for a named
      // FunctionExpression and for the object of a `with` even when ES6 block
      // scoping is disabled.
      if (!es6BlockScoping && !scopeNeedsBindingPerEvaluation(s))
        return false;
      if (!scopeHasAllocatableDecls(s, kw_))
        return false;
      return s->hasCapturedDecl || s->localEval || semInfo_->hasLazyChildren ||
          debugMode_;
    };

    llvh::SmallPtrSet<const ESTree::ObjectExpressionNode *, 4> claimedHomeObjs;

    auto collectUnclaimedHomeObjs =
        [&](ESTree::Node *tree,
            llvh::SmallVectorImpl<const ESTree::ObjectExpressionNode *> &out) {
          llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4> objs;
          collectSubtreeHomeObjs(
              tree, kw_, debugMode_, objs, onDepthExceeded, &prepassFailed);
          bool found = false;
          for (const ESTree::ObjectExpressionNode *obj : objs) {
            if (claimedHomeObjs.count(obj))
              continue;
            out.push_back(obj);
            found = true;
          }
          return found;
        };

    auto collectUnclaimedScopes =
        [&](ESTree::Node *tree,
            llvh::SmallVectorImpl<sema::LexicalScope *> &out) {
          llvh::SmallVector<sema::LexicalScope *, 4> subScopes;
          collectSubtreeScopes(
              tree, subScopes, onDepthExceeded, &prepassFailed);
          bool needsEnv = false;
          for (sema::LexicalScope *s : subScopes) {
            if (scopeOwner_.count(s))
              continue;
            if (!es6BlockScoping && !scopeNeedsBindingPerEvaluation(s))
              continue;
            out.push_back(s);
            if (scopeNeedsEnv(s))
              needsEnv = true;
          }
          return needsEnv;
        };

    auto claimWhileLike = [&](ESTree::Node *loop,
                              ESTree::Node *test,
                              ESTree::Node *body) {
      llvh::SmallVector<sema::LexicalScope *, 4> unclaimedTest;
      llvh::SmallVector<sema::LexicalScope *, 4> unclaimedBody;
      bool testNeedsEnv = collectUnclaimedScopes(test, unclaimedTest);
      bool bodyNeedsEnv = collectUnclaimedScopes(body, unclaimedBody);

      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedTestHomeObjs;
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedBodyHomeObjs;
      bool testNeedsHomeObj =
          collectUnclaimedHomeObjs(test, unclaimedTestHomeObjs);
      bool bodyNeedsHomeObj =
          collectUnclaimedHomeObjs(body, unclaimedBodyHomeObjs);

      if (testNeedsEnv || testNeedsHomeObj) {
        loopKinds[loop] = LoopEnvKind::WhileTestEnv;
        auto &owned = loopOwnedScopes_[loop];
        for (sema::LexicalScope *s : unclaimedTest) {
          if (scopeOwner_.try_emplace(s, loop).second)
            owned.push_back(s);
        }
        for (sema::LexicalScope *s : unclaimedBody) {
          if (scopeOwner_.try_emplace(s, loop).second)
            owned.push_back(s);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedTestHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedBodyHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
      } else if (bodyNeedsEnv || bodyNeedsHomeObj) {
        loopKinds[loop] = LoopEnvKind::WhileBodyEnv;
        auto &owned = loopOwnedScopes_[loop];
        for (sema::LexicalScope *s : unclaimedBody) {
          if (scopeOwner_.try_emplace(s, loop).second)
            owned.push_back(s);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedBodyHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
      }
    };

    auto claimFor = [&](ESTree::ForStatementNode *n) {
      sema::LexicalScope *headScope = n->getScope();
      bool hasLetConstHeader = false;
      if (es6BlockScoping) {
        if (auto *vd = llvh::dyn_cast_or_null<ESTree::VariableDeclarationNode>(
                n->_init)) {
          hasLetConstHeader = (vd->_kind != kw_.identVar) && headScope &&
              scopeHasAllocatableDecls(headScope, kw_);
        }
      }

      llvh::SmallVector<sema::LexicalScope *, 4> unclaimedInit;
      llvh::SmallVector<sema::LexicalScope *, 4> unclaimedTestUpdate;
      llvh::SmallVector<sema::LexicalScope *, 4> unclaimedBody;
      collectUnclaimedScopes(n->_init, unclaimedInit);
      bool testNeedsEnv = collectUnclaimedScopes(n->_test, unclaimedTestUpdate);
      bool updateNeedsEnv =
          collectUnclaimedScopes(n->_update, unclaimedTestUpdate);
      bool bodyNeedsEnv = collectUnclaimedScopes(n->_body, unclaimedBody);
      bool testOrUpdateNeedsEnv = testNeedsEnv || updateNeedsEnv;

      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedInitHomeObjs;
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedTestUpdateHomeObjs;
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedBodyHomeObjs;
      collectUnclaimedHomeObjs(n->_init, unclaimedInitHomeObjs);
      bool testNeedsHomeObj =
          collectUnclaimedHomeObjs(n->_test, unclaimedTestUpdateHomeObjs);
      bool updateNeedsHomeObj =
          collectUnclaimedHomeObjs(n->_update, unclaimedTestUpdateHomeObjs);
      bool bodyNeedsHomeObj =
          collectUnclaimedHomeObjs(n->_body, unclaimedBodyHomeObjs);
      bool testOrUpdateNeedsHomeObj = testNeedsHomeObj || updateNeedsHomeObj;

      bool headNeedsEnv = hasLetConstHeader && scopeNeedsEnv(headScope);
      bool headerHasClosure = hasLetConstHeader &&
          (!treeDoesNotCapture(n->_init) || !treeDoesNotCapture(n->_test) ||
           !treeDoesNotCapture(n->_update) || semInfo_->hasLazyChildren);

      if ((headNeedsEnv && headerHasClosure) || testOrUpdateNeedsEnv ||
          testOrUpdateNeedsHomeObj) {
        loopKinds[n] = LoopEnvKind::ForScopedEnv;
        auto &owned = loopOwnedScopes_[n];
        if (hasLetConstHeader && scopeOwner_.try_emplace(headScope, n).second) {
          owned.push_back(headScope);
        }
        for (sema::LexicalScope *s : unclaimedInit) {
          if (scopeOwner_.try_emplace(s, n).second)
            owned.push_back(s);
        }
        for (sema::LexicalScope *s : unclaimedTestUpdate) {
          if (scopeOwner_.try_emplace(s, n).second)
            owned.push_back(s);
        }
        for (sema::LexicalScope *s : unclaimedBody) {
          if (scopeOwner_.try_emplace(s, n).second)
            owned.push_back(s);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedInitHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
        for (const ESTree::ObjectExpressionNode *obj :
             unclaimedTestUpdateHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedBodyHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
      } else if (headNeedsEnv || bodyNeedsEnv || bodyNeedsHomeObj) {
        loopKinds[n] = LoopEnvKind::ForBodyEnv;
        auto &owned = loopOwnedScopes_[n];
        if (hasLetConstHeader && scopeOwner_.try_emplace(headScope, n).second) {
          owned.push_back(headScope);
        }
        for (sema::LexicalScope *s : unclaimedBody) {
          if (scopeOwner_.try_emplace(s, n).second)
            owned.push_back(s);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedBodyHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
      }
    };

    auto claimForInOf = [&](ESTree::Node *loop,
                            sema::LexicalScope *headScope,
                            ESTree::Node *left,
                            ESTree::Node *right,
                            ESTree::Node *body) {
      llvh::SmallVector<sema::LexicalScope *, 4> unclaimed;
      bool subNeedsEnv = collectUnclaimedScopes(left, unclaimed);
      subNeedsEnv |= collectUnclaimedScopes(right, unclaimed);
      subNeedsEnv |= collectUnclaimedScopes(body, unclaimed);

      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedIterHomeObjs;
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>
          unclaimedRightHomeObjs;
      bool leftNeedsHomeObj =
          collectUnclaimedHomeObjs(left, unclaimedIterHomeObjs);
      bool bodyNeedsHomeObj =
          collectUnclaimedHomeObjs(body, unclaimedIterHomeObjs);
      collectUnclaimedHomeObjs(right, unclaimedRightHomeObjs);

      bool headNeedsEnv = headScope && scopeNeedsEnv(headScope);
      if (headNeedsEnv || subNeedsEnv || leftNeedsHomeObj || bodyNeedsHomeObj) {
        loopKinds[loop] = LoopEnvKind::ForInOfEnv;
        auto &owned = loopOwnedScopes_[loop];
        if (es6BlockScoping && headScope &&
            scopeOwner_.try_emplace(headScope, loop).second) {
          owned.push_back(headScope);
        }
        for (sema::LexicalScope *s : unclaimed) {
          if (scopeOwner_.try_emplace(s, loop).second)
            owned.push_back(s);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedIterHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
        for (const ESTree::ObjectExpressionNode *obj : unclaimedRightHomeObjs) {
          claimedHomeObjs.insert(obj);
        }
      }
    };

    walkCurrentFuncExecutableAST(
        kLoopStatementMask,
        [](ESTree::Node *) { return true; },
        [&](ESTree::Node *n) {
          switch (n->getKind()) {
            case ESTree::NodeKind::WhileStatement: {
              auto *w = llvh::cast<ESTree::WhileStatementNode>(n);
              claimWhileLike(w, w->_test, w->_body);
              break;
            }
            case ESTree::NodeKind::DoWhileStatement: {
              auto *dw = llvh::cast<ESTree::DoWhileStatementNode>(n);
              claimWhileLike(dw, dw->_test, dw->_body);
              break;
            }
            case ESTree::NodeKind::ForStatement:
              claimFor(llvh::cast<ESTree::ForStatementNode>(n));
              break;
            case ESTree::NodeKind::ForInStatement: {
              auto *fi = llvh::cast<ESTree::ForInStatementNode>(n);
              claimForInOf(
                  fi, fi->getScope(), fi->_left, fi->_right, fi->_body);
              break;
            }
            case ESTree::NodeKind::ForOfStatement: {
              auto *fo = llvh::cast<ESTree::ForOfStatementNode>(n);
              claimForInOf(
                  fo, fo->getScope(), fo->_left, fo->_right, fo->_body);
              break;
            }
            default:
              break;
          }
        },
        onDepthExceeded,
        &prepassFailed);
    if (prepassFailed)
      return false;

    if (!loopKinds.empty()) {
      llvh::SmallVector<const ESTree::Node *, 4> stack;
      walkCurrentFuncExecutableAST(
          kLoopStatementMask,
          [&](ESTree::Node *n) -> bool {
            if (loopKinds.count(n)) {
              loopPreOrder_.push_back(n);
              loopParent[n] = stack.empty() ? nullptr : stack.back();
              stack.push_back(n);
            }
            return true;
          },
          [&](ESTree::Node *n) {
            if (!stack.empty() && stack.back() == n) {
              stack.pop_back();
            }
          },
          onDepthExceeded,
          &prepassFailed);
      if (prepassFailed)
        return false;
    }
  }

  // Shared helper walking the current function's executable AST while pushing
  // and popping enclosing capturing-loop outer/iteration regions.
  auto walkWithLoopEnvs =
      [&](const DirectNodeKindMask &innerMask,
          llvh::function_ref<bool(const ESTree::Node *)> hasOuterForBodyEnv,
          llvh::function_ref<void(const ESTree::Node *, bool)> pushLoop,
          llvh::function_ref<void()> popLoop,
          llvh::function_ref<bool(ESTree::Node *)> onEnter,
          llvh::function_ref<void(ESTree::Node *)> onLeave) {
        const DirectNodeKindMask effectiveMask =
            loopKinds.empty() ? innerMask : (innerMask | kLoopStatementMask);
        struct LoopEnvWalker {
          const llvh::DenseMap<const ESTree::Node *, LoopEnvKind> &loopKinds;
          const DirectNodeKindMask &effectiveMask;
          llvh::function_ref<bool(const ESTree::Node *)> hasOuterForBodyEnv;
          llvh::function_ref<void(const ESTree::Node *, bool)> pushLoop;
          llvh::function_ref<void()> popLoop;
          llvh::function_ref<bool(ESTree::Node *)> onEnter;
          llvh::function_ref<void(ESTree::Node *)> onLeave;
          llvh::function_ref<void(ESTree::Node *)> onDepthExceeded;
          const bool *stopFlag;
          llvh::SmallVector<const ESTree::Node *, 4> pushedLoops{};

          void walkSubtree(ESTree::Node *root) {
            if (!root || *stopFlag)
              return;
            walkDirectExecutableAST(
                root,
                effectiveMask,
                [this](ESTree::Node *n) { return handleEnter(n); },
                [this](ESTree::Node *n) { handleLeave(n); },
                onDepthExceeded,
                stopFlag);
          }

          bool handleEnter(ESTree::Node *n) {
            auto it = loopKinds.find(n);
            if (it != loopKinds.end()) {
              LoopEnvKind kind = it->second;
              if (auto *w = llvh::dyn_cast<ESTree::WhileStatementNode>(n)) {
                if (kind == LoopEnvKind::WhileTestEnv) {
                  pushLoop(n, false);
                  pushedLoops.push_back(n);
                  return true;
                }
                walkSubtree(w->_test);
                pushLoop(n, false);
                walkSubtree(w->_body);
                popLoop();
                return false;
              }
              if (auto *dw = llvh::dyn_cast<ESTree::DoWhileStatementNode>(n)) {
                if (kind == LoopEnvKind::WhileTestEnv) {
                  pushLoop(n, false);
                  pushedLoops.push_back(n);
                  return true;
                }
                pushLoop(n, false);
                walkSubtree(dw->_body);
                popLoop();
                walkSubtree(dw->_test);
                return false;
              }
              if (auto *f = llvh::dyn_cast<ESTree::ForStatementNode>(n)) {
                if (kind == LoopEnvKind::ForBodyEnv) {
                  const bool hasOuter = hasOuterForBodyEnv(n);
                  if (hasOuter)
                    pushLoop(n, true);
                  walkSubtree(f->_init);
                  walkSubtree(f->_test);
                  walkSubtree(f->_update);
                  if (hasOuter)
                    popLoop();
                  pushLoop(n, false);
                  walkSubtree(f->_body);
                  popLoop();
                  return false;
                }
                pushLoop(n, false);
                pushedLoops.push_back(n);
                return true;
              }
              pushLoop(n, false);
              pushedLoops.push_back(n);
              return true;
            }
            return onEnter(n);
          }

          void handleLeave(ESTree::Node *n) {
            if (!pushedLoops.empty() && pushedLoops.back() == n) {
              pushedLoops.pop_back();
              popLoop();
              return;
            }
            if (onLeave)
              onLeave(n);
          }
        };

        LoopEnvWalker w{
            loopKinds,
            effectiveMask,
            hasOuterForBodyEnv,
            pushLoop,
            popLoop,
            onEnter,
            onLeave,
            onDepthExceeded,
            &prepassFailed};
        walkCurrentFuncExecutableAST(
            effectiveMask,
            [&w](ESTree::Node *n) { return w.handleEnter(n); },
            [&w](ESTree::Node *n) { w.handleLeave(n); },
            onDepthExceeded,
            &prepassFailed);
      };

  // Discover ObjectExpressionNodes with ES6 methods or accessors needing a
  // hidden `homeObject` slot (`usesSuper`, arrows, lazy methods, or
  // DebugInfoSetting::ALL) in their enclosing materialized Environment.
  llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4> rootHomeObjNodes;
  llvh::DenseMap<
      const ESTree::Node *,
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>>
      loopOuterHomeObjNodes;
  llvh::DenseMap<
      const ESTree::Node *,
      llvh::SmallVector<const ESTree::ObjectExpressionNode *, 4>>
      loopIterHomeObjNodes;

  const bool isGen = isAnyGeneratorOuter();

  {
    llvh::SmallVector<std::pair<const ESTree::Node *, bool>, 4> ownerStack;
    walkWithLoopEnvs(
        kObjectExprMask,
        [&](const ESTree::Node *n) {
          auto *f = llvh::cast<ESTree::ForStatementNode>(n);
          return (debugMode_ || isGen) && f->getScope() &&
              scopeOwner_.lookup(f->getScope()) == f &&
              scopeHasAllocatableDecls(f->getScope(), kw_);
        },
        [&](const ESTree::Node *loop, bool isOuter) {
          ownerStack.push_back({loop, isOuter});
        },
        [&]() { ownerStack.pop_back(); },
        [&](ESTree::Node *n) -> bool {
          if (auto *obj = llvh::dyn_cast<ESTree::ObjectExpressionNode>(n)) {
            if (objectNeedsHomeObject(obj, kw_, debugMode_)) {
              if (ownerStack.empty()) {
                rootHomeObjNodes.push_back(obj);
              } else if (ownerStack.back().second) {
                loopOuterHomeObjNodes[ownerStack.back().first].push_back(obj);
              } else {
                loopIterHomeObjNodes[ownerStack.back().first].push_back(obj);
              }
            }
          }
          return true;
        },
        /* onLeave */ {});
    if (prepassFailed)
      return false;
  }

  // Decide root environment materialization considering only root-owned scopes.
  bool anyRootCapturedOrEval = false;
  bool anyLocalEval = false;
  for (sema::LexicalScope *scope : scopes) {
    if (scope->localEval) {
      anyLocalEval = true;
    }
    if (scopeOwner_.count(scope))
      continue;
    if (scope->hasCapturedDecl || scope->localEval) {
      anyRootCapturedOrEval = true;
    }
  }

  const bool inheritedArgsSlot = curCapturedState_.argumentsSlot.isValid();
  const bool isClassConstructor =
      semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::Base ||
      semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::Derived;
  const bool needsArrowCaptureState =
      !isArrowLike_ && !isClassConstructor && semInfo_->containsArrowFunctions;
  const bool needsEvalArgsCapture = isEval_ && !inheritedArgsSlot &&
      semInfo_->containsArrowFunctionsUsingArguments;
  materializeRoot_ = isGen || debugMode_ || semInfo_->hasLazyChildren ||
      anyRootCapturedOrEval || isClassConstructor || needsArrowCaptureState ||
      needsEvalArgsCapture || !rootHomeObjNodes.empty();

  // Populate root ScopeEntry once if S_root is materialized.
  if (materializeRoot_) {
    llvh::SmallVector<const sema::Decl *, 8> visibleEnvDecls;
    llvh::SmallVector<const sema::Decl *, 4> hiddenEnvDecls;

    for (sema::LexicalScope *scope : scopes) {
      if (scopeOwner_.count(scope))
        continue;
      const bool forceAllEnv =
          isGen || debugMode_ || semInfo_->hasLazyChildren || scope->localEval;
      for (sema::Decl *decl : scope->decls) {
        if (!isAllocatableLocalDecl(decl, kw_))
          continue;
        if (forceAllEnv || decl->captured) {
          if (isHiddenDecl(decl)) {
            hiddenEnvDecls.push_back(decl);
          } else {
            visibleEnvDecls.push_back(decl);
          }
        }
      }
    }

    DirectScopeTable::ScopeEntry entry{};
    entry.id = static_cast<DirectScopeID>(modCtx_.scopeTable.scopes.size() + 1);
    entry.parentID = parentDirectScopeID_;
    entry.parentTable = parentScopeTable_;
    entry.envDepth = incomingEnvDepth_ + 1;

    // Visible user Decl slots [0 .. numVisibleSlots).
    for (const sema::Decl *decl : visibleEnvDecls) {
      uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(decl);
      modCtx_.scopeTable.declSlots[{entry.id, decl}] = slot;
      envDeclStorage_.emplace_back(
          decl,
          DeclStorage{
              DeclStorage::Kind::EnvSlot, entry.envDepth, slot, entry.id});
    }
    entry.numVisibleSlots = static_cast<uint32_t>(entry.slotDecls.size());

    // Hidden Decl slots (see isHiddenDecl()).
    for (const sema::Decl *decl : hiddenEnvDecls) {
      uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(decl);
      modCtx_.scopeTable.declSlots[{entry.id, decl}] = slot;
      envDeclStorage_.emplace_back(
          decl,
          DeclStorage{
              DeclStorage::Kind::EnvSlot, entry.envDepth, slot, entry.id});
    }

    // Hidden synthetic slots for generators/async functions, class
    // constructors, arrow capture, or eval-arguments capture (`this`,
    // `new.target`, `arguments`). Preserve any incoming `homeObjectSlot` /
    // class context slots!
    if (isGen) {
      if (!isArrowLike_) {
        curCapturedState_.thisSlot = EnvSlotRef{};
        curCapturedState_.newTargetSlot = EnvSlotRef{};
        curCapturedState_.argumentsSlot = EnvSlotRef{};

        uint32_t thisSlot = static_cast<uint32_t>(entry.slotDecls.size());
        entry.slotDecls.push_back(nullptr);
        curCapturedState_.thisSlot = EnvSlotRef{entry.envDepth, thisSlot};

        if (semInfo_->containsArrowFunctions || debugMode_) {
          uint32_t newTargetSlot =
              static_cast<uint32_t>(entry.slotDecls.size());
          entry.slotDecls.push_back(nullptr);
          curCapturedState_.newTargetSlot =
              EnvSlotRef{entry.envDepth, newTargetSlot};
        }

        if (semInfo_->usesArguments ||
            semInfo_->containsArrowFunctionsUsingArguments || anyLocalEval ||
            debugMode_) {
          uint32_t argsSlot = static_cast<uint32_t>(entry.slotDecls.size());
          const sema::Decl *argsDecl = semInfo_->argumentsDecl.hasValue()
              ? *semInfo_->argumentsDecl
              : nullptr;
          entry.slotDecls.push_back(argsDecl);
          curCapturedState_.argumentsSlot =
              EnvSlotRef{entry.envDepth, argsSlot};
          ownsArgumentsSlot_ = true;
        }
      }
      // Arrow async (`async () =>`) preserves incoming `curCapturedState_`
      // unchanged (`ownsArgumentsSlot_` remains false).
    } else if (isClassConstructor) {
      curCapturedState_.thisSlot = EnvSlotRef{};
      curCapturedState_.newTargetSlot = EnvSlotRef{};
      curCapturedState_.argumentsSlot = EnvSlotRef{};

      // Base and Derived class constructors always allocate hidden `thisSlot`
      // in S_root.
      uint32_t thisSlot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(nullptr);
      curCapturedState_.thisSlot = EnvSlotRef{entry.envDepth, thisSlot};

      if (semInfo_->containsArrowFunctions || debugMode_) {
        uint32_t newTargetSlot = static_cast<uint32_t>(entry.slotDecls.size());
        entry.slotDecls.push_back(nullptr);
        curCapturedState_.newTargetSlot =
            EnvSlotRef{entry.envDepth, newTargetSlot};
      }

      if (semInfo_->containsArrowFunctionsUsingArguments ||
          (debugMode_ && semInfo_->containsArrowFunctions)) {
        uint32_t argsSlot = static_cast<uint32_t>(entry.slotDecls.size());
        const sema::Decl *argsDecl = semInfo_->argumentsDecl.hasValue()
            ? *semInfo_->argumentsDecl
            : nullptr;
        entry.slotDecls.push_back(argsDecl);
        curCapturedState_.argumentsSlot = EnvSlotRef{entry.envDepth, argsSlot};
        ownsArgumentsSlot_ = true;
      }
    } else if (needsArrowCaptureState) {
      curCapturedState_.thisSlot = EnvSlotRef{};
      curCapturedState_.newTargetSlot = EnvSlotRef{};
      curCapturedState_.argumentsSlot = EnvSlotRef{};

      uint32_t thisSlot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(nullptr);
      curCapturedState_.thisSlot = EnvSlotRef{entry.envDepth, thisSlot};

      uint32_t newTargetSlot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(nullptr);
      curCapturedState_.newTargetSlot =
          EnvSlotRef{entry.envDepth, newTargetSlot};

      if (semInfo_->containsArrowFunctionsUsingArguments ||
          (debugMode_ && semInfo_->containsArrowFunctions)) {
        uint32_t argsSlot = static_cast<uint32_t>(entry.slotDecls.size());
        const sema::Decl *argsDecl = semInfo_->argumentsDecl.hasValue()
            ? *semInfo_->argumentsDecl
            : nullptr;
        entry.slotDecls.push_back(argsDecl);
        curCapturedState_.argumentsSlot = EnvSlotRef{entry.envDepth, argsSlot};
        ownsArgumentsSlot_ = true;
      }
    } else if (needsEvalArgsCapture) {
      uint32_t argsSlot = static_cast<uint32_t>(entry.slotDecls.size());
      const sema::FunctionInfo *nearestNonArrow =
          semCtx_.nearestNonArrow(semInfo_);
      const sema::Decl *argsDecl =
          (nearestNonArrow && nearestNonArrow->argumentsDecl.hasValue())
          ? *nearestNonArrow->argumentsDecl
          : nullptr;
      entry.slotDecls.push_back(argsDecl);
      curCapturedState_.argumentsSlot = EnvSlotRef{entry.envDepth, argsSlot};
      ownsArgumentsSlot_ = true;
    }

    // Hidden homeObject slots for object literals with methods/accessors in
    // S_root (`usesSuper`, arrows, lazy methods, or Debug ALL).
    for (const ESTree::ObjectExpressionNode *obj : rootHomeObjNodes) {
      uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(nullptr);
      objHomeObjectSlots_[obj] = EnvSlotRef{entry.envDepth, slot};
    }

    entry.envSize = static_cast<uint32_t>(entry.slotDecls.size());
    rootEnvSize_ = entry.envSize;
    rootDirectScopeID_ = entry.id;

    for (sema::LexicalScope *scope : scopes) {
      if (!scopeOwner_.count(scope)) {
        modCtx_.scopeTable.primaryScopeID[scope] = rootDirectScopeID_;
      }
    }
    modCtx_.scopeTable.scopes.push_back(std::move(entry));
  }

  // Create ScopeEntry once for each capturing loop in parent-before-child
  // pre-order.
  for (const ESTree::Node *loopNode : loopPreOrder_) {
    LoopEnvInfo desc{};
    desc.kind = loopKinds[loopNode];

    const ESTree::Node *enclosingLoop = loopParent[loopNode];
    DirectScopeID parentSID = kInvalidDirectScopeID;
    const DirectScopeTable *parentTbl = nullptr;
    uint32_t parentDepth = 0;
    if (enclosingLoop) {
      const LoopEnvInfo &parentDesc = loopEnvInfo_[enclosingLoop];
      parentSID = parentDesc.iterScopeID;
      parentTbl = &modCtx_.scopeTable;
      parentDepth = parentDesc.iterEnvDepth;
    } else if (materializeRoot_) {
      parentSID = rootDirectScopeID_;
      parentTbl = &modCtx_.scopeTable;
      parentDepth = incomingEnvDepth_ + 1;
    } else {
      parentSID = parentDirectScopeID_;
      parentTbl = parentScopeTable_;
      parentDepth = incomingEnvDepth_;
    }

    const sema::LexicalScope *forBodyHeadScope = nullptr;
    const sema::LexicalScope *forScopedHeadScope = nullptr;
    if (desc.kind == LoopEnvKind::ForBodyEnv) {
      const sema::LexicalScope *hs =
          llvh::cast<ESTree::ForStatementNode>(loopNode)->getScope();
      if (hs && scopeOwner_.lookup(hs) == loopNode) {
        forBodyHeadScope = hs;
      }
    } else if (desc.kind == LoopEnvKind::ForScopedEnv) {
      const sema::LexicalScope *hs =
          llvh::cast<ESTree::ForStatementNode>(loopNode)->getScope();
      if (hs && scopeOwner_.lookup(hs) == loopNode) {
        forScopedHeadScope = hs;
      }
    }

    // Under DebugInfoSetting::ALL or inside generators, a ForBodyEnv with
    // `let`/`const` header bindings materializes a distinct outer header
    // physical Environment (`outerScopeID`, sibling of `iterScopeID` under
    // `parentSID`) so pausing in the `for (let)` header vs. body carries
    // distinct DirectScopeIDs and never leaves header bindings in unspilled
    // LocalRegs.
    llvh::DenseMap<const sema::Decl *, DeclStorage> forBodyOuterEnvStorage;
    if ((debugMode_ || isGen) && forBodyHeadScope &&
        scopeHasAllocatableDecls(forBodyHeadScope, kw_)) {
      DirectScopeTable::ScopeEntry outerEntry{};
      outerEntry.id =
          static_cast<DirectScopeID>(modCtx_.scopeTable.scopes.size() + 1);
      outerEntry.parentID = parentSID;
      outerEntry.parentTable = parentTbl;
      outerEntry.envDepth = parentDepth + 1;

      llvh::SmallVector<const sema::Decl *, 4> headVis;
      llvh::SmallVector<const sema::Decl *, 2> headHid;
      for (sema::Decl *decl : forBodyHeadScope->decls) {
        if (!isAllocatableLocalDecl(decl, kw_))
          continue;
        if (isHiddenDecl(decl)) {
          headHid.push_back(decl);
        } else {
          headVis.push_back(decl);
        }
      }
      for (const sema::Decl *decl : headVis) {
        uint32_t slot = static_cast<uint32_t>(outerEntry.slotDecls.size());
        outerEntry.slotDecls.push_back(decl);
        modCtx_.scopeTable.declSlots[{outerEntry.id, decl}] = slot;
        DeclStorage st{
            DeclStorage::Kind::EnvSlot,
            outerEntry.envDepth,
            slot,
            outerEntry.id};
        forBodyOuterEnvStorage[decl] = st;
        envDeclStorage_.emplace_back(decl, st);
      }
      outerEntry.numVisibleSlots =
          static_cast<uint32_t>(outerEntry.slotDecls.size());
      for (const sema::Decl *decl : headHid) {
        uint32_t slot = static_cast<uint32_t>(outerEntry.slotDecls.size());
        outerEntry.slotDecls.push_back(decl);
        modCtx_.scopeTable.declSlots[{outerEntry.id, decl}] = slot;
        DeclStorage st{
            DeclStorage::Kind::EnvSlot,
            outerEntry.envDepth,
            slot,
            outerEntry.id};
        forBodyOuterEnvStorage[decl] = st;
        envDeclStorage_.emplace_back(decl, st);
      }
      auto outerHoIt = loopOuterHomeObjNodes.find(loopNode);
      if (outerHoIt != loopOuterHomeObjNodes.end()) {
        for (const ESTree::ObjectExpressionNode *obj : outerHoIt->second) {
          uint32_t slot = static_cast<uint32_t>(outerEntry.slotDecls.size());
          outerEntry.slotDecls.push_back(nullptr);
          objHomeObjectSlots_[obj] = EnvSlotRef{outerEntry.envDepth, slot};
        }
      }
      outerEntry.envSize = static_cast<uint32_t>(outerEntry.slotDecls.size());

      desc.outerScopeID = outerEntry.id;
      desc.outerEnvDepth = outerEntry.envDepth;
      desc.outerEnvSize = outerEntry.envSize;
      modCtx_.scopeTable.primaryScopeID[forBodyHeadScope] = outerEntry.id;
      modCtx_.scopeTable.scopes.push_back(std::move(outerEntry));
    }

    DirectScopeTable::ScopeEntry entry{};
    entry.id = static_cast<DirectScopeID>(modCtx_.scopeTable.scopes.size() + 1);
    entry.parentID = parentSID;
    entry.parentTable = parentTbl;
    entry.envDepth = parentDepth + 1;

    llvh::SmallVector<const sema::Decl *, 8> visDecls;
    llvh::SmallVector<const sema::Decl *, 4> hidDecls;

    for (sema::LexicalScope *scope : loopOwnedScopes_[loopNode]) {
      const bool forceAllEnv =
          isGen || debugMode_ || semInfo_->hasLazyChildren || scope->localEval;
      for (sema::Decl *decl : scope->decls) {
        if (!isAllocatableLocalDecl(decl, kw_))
          continue;
        if (forceAllEnv || decl->captured) {
          if (isHiddenDecl(decl)) {
            hidDecls.push_back(decl);
          } else {
            visDecls.push_back(decl);
          }
        }
      }
    }

    auto assignEnvDecl = [&](const sema::Decl *decl) {
      uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
      entry.slotDecls.push_back(decl);
      modCtx_.scopeTable.declSlots[{entry.id, decl}] = slot;
      DeclStorage envSt{
          DeclStorage::Kind::EnvSlot, entry.envDepth, slot, entry.id};
      if (forBodyHeadScope && decl->scope == forBodyHeadScope) {
        auto outerIt = forBodyOuterEnvStorage.find(decl);
        DeclStorage outerSt = (outerIt != forBodyOuterEnvStorage.end())
            ? outerIt->second
            : DeclStorage{};
        // Outer loop-carried copy lives in outerEnv (under ALL/generators) or a
        // dedicated fixed LocalReg assigned per-attempt in LoopEnvInfo
        // (non-debug non-generator); inner per-iteration copy lives in bodyEnv.
        desc.forVarCopies.push_back(
            LoopEnvInfo::ForVarCopy{decl, outerSt, envSt});
      } else {
        if (forScopedHeadScope && decl->scope == forScopedHeadScope) {
          desc.scopedCarryDecls.push_back(decl);
        }
        envDeclStorage_.emplace_back(decl, envSt);
      }
    };

    for (const sema::Decl *decl : visDecls) {
      assignEnvDecl(decl);
    }
    entry.numVisibleSlots = static_cast<uint32_t>(entry.slotDecls.size());
    for (const sema::Decl *decl : hidDecls) {
      assignEnvDecl(decl);
    }
    auto iterHoIt = loopIterHomeObjNodes.find(loopNode);
    if (iterHoIt != loopIterHomeObjNodes.end()) {
      for (const ESTree::ObjectExpressionNode *obj : iterHoIt->second) {
        uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
        entry.slotDecls.push_back(nullptr);
        objHomeObjectSlots_[obj] = EnvSlotRef{entry.envDepth, slot};
      }
    }
    entry.envSize = static_cast<uint32_t>(entry.slotDecls.size());

    desc.iterScopeID = entry.id;
    desc.iterEnvDepth = entry.envDepth;
    desc.iterEnvSize = entry.envSize;

    for (sema::LexicalScope *scope : loopOwnedScopes_[loopNode]) {
      if (desc.outerScopeID != kInvalidDirectScopeID &&
          scope == forBodyHeadScope) {
        continue;
      }
      modCtx_.scopeTable.primaryScopeID[scope] = entry.id;
    }
    modCtx_.scopeTable.scopes.push_back(std::move(entry));
    loopEnvInfo_[loopNode] = std::move(desc);
  }

  // Allocate ONE ScopeEntry and DirectClassMeta per ClassLikeNode in
  // parent-before-child order, nested under S_root, capturing loops, or
  // enclosing ClassLikeNode scopes (reused across normal->wide retries).
  if (hasClasses) {
    struct EnclosingScope {
      DirectScopeID scopeID{kInvalidDirectScopeID};
      const DirectScopeTable *table{nullptr};
      uint32_t envDepth{0};
    };

    llvh::SmallVector<EnclosingScope, 8> parentStack;
    if (materializeRoot_) {
      parentStack.push_back(
          EnclosingScope{
              rootDirectScopeID_, &modCtx_.scopeTable, incomingEnvDepth_ + 1});
    } else {
      parentStack.push_back(
          EnclosingScope{
              parentDirectScopeID_, parentScopeTable_, incomingEnvDepth_});
    }

    llvh::SmallVector<const ESTree::Node *, 4> classStack;
    walkWithLoopEnvs(
        kClassLikeMask,
        [&](const ESTree::Node *n) {
          return loopEnvInfo_[n].outerScopeID != kInvalidDirectScopeID;
        },
        [&](const ESTree::Node *loop, bool isOuter) {
          const LoopEnvInfo &desc = loopEnvInfo_[loop];
          parentStack.push_back(
              isOuter
                  ? EnclosingScope{desc.outerScopeID, &modCtx_.scopeTable, desc.outerEnvDepth}
                  : EnclosingScope{
                        desc.iterScopeID,
                        &modCtx_.scopeTable,
                        desc.iterEnvDepth});
        },
        [&]() { parentStack.pop_back(); },
        [&](ESTree::Node *n) -> bool {
          auto *classNode = llvh::dyn_cast<ESTree::ClassLikeNode>(n);
          if (!classNode)
            return true;

          sema::LexicalScope *classScope = classNode->getScope();
          assert(classScope && "ClassLikeNode must have a LexicalScope");
          const EnclosingScope parent = parentStack.back();

          DirectScopeTable::ScopeEntry entry{};
          entry.id =
              static_cast<DirectScopeID>(modCtx_.scopeTable.scopes.size() + 1);
          entry.parentID = parent.scopeID;
          entry.parentTable = parent.table;
          entry.envDepth = parent.envDepth + 1;
          entry.numVisibleSlots = 0;

          modCtx_.classMetas.push_back(std::make_unique<DirectClassMeta>());
          DirectClassMeta &meta = *modCtx_.classMetas.back();
          meta.classScopeID = entry.id;
          meta.envDepth = entry.envDepth;

          auto allocNullSlot = [&]() -> EnvSlotRef {
            uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
            entry.slotDecls.push_back(nullptr);
            return EnvSlotRef{entry.envDepth, slot};
          };

          llvh::SmallVector<const sema::Decl *, 4> privateMethodDecls;
          for (sema::Decl *decl : classScope->decls) {
            if (decl->generic)
              continue;
            if (decl->kind == sema::Decl::Kind::ClassExprName) {
              meta.classExprNameDecl = decl;
              uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
              entry.slotDecls.push_back(decl);
              modCtx_.scopeTable.declSlots[{entry.id, decl}] = slot;
              envDeclStorage_.emplace_back(
                  decl,
                  DeclStorage{
                      DeclStorage::Kind::EnvSlot,
                      entry.envDepth,
                      slot,
                      entry.id});
            } else if (decl->kind == sema::Decl::Kind::PrivateField) {
              uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
              entry.slotDecls.push_back(decl);
              modCtx_.scopeTable.declSlots[{entry.id, decl}] = slot;
              meta.privateFieldSlots[decl] = EnvSlotRef{entry.envDepth, slot};
              meta.orderedPrivateFields.push_back(decl);
              envDeclStorage_.emplace_back(
                  decl,
                  DeclStorage{
                      DeclStorage::Kind::EnvSlot,
                      entry.envDepth,
                      slot,
                      entry.id});
            } else if (sema::Decl::isKindPrivateName(decl->kind)) {
              if (decl->special == sema::Decl::Special::PrivateStatic) {
                meta.hasStaticPrivateMethod = true;
              } else {
                meta.hasInstancePrivateMethod = true;
              }
              privateMethodDecls.push_back(decl);
            }
          }

          meta.classVarSlot = allocNullSlot();
          meta.prototypeVarSlot = allocNullSlot();

          auto *classDec =
              ESTree::getDecoration<ESTree::ClassLikeDecoration>(classNode);
          if (classDec &&
              classDec->instanceElementsInitFunctionInfo != nullptr) {
            meta.instElemInitFuncSlot = allocNullSlot();
          }

          if (meta.hasStaticPrivateMethod) {
            meta.staticBrandSlot = allocNullSlot();
          }
          if (meta.hasInstancePrivateMethod) {
            meta.instanceBrandSlot = allocNullSlot();
          }

          for (const sema::Decl *decl : privateMethodDecls) {
            const bool isStatic =
                (decl->special == sema::Decl::Special::PrivateStatic);
            DirectPrivateSlotInfo pInfo{};
            pInfo.brandSlot =
                isStatic ? meta.staticBrandSlot : meta.instanceBrandSlot;
            // Standalone PrivateMethod, PrivateGetter, AND standalone
            // PrivateSetter all store their closure in funcOrGetterSlot;
            // PrivateGetterSetter additionally allocates setterSlot.
            pInfo.funcOrGetterSlot = allocNullSlot();
            if (decl->kind == sema::Decl::Kind::PrivateGetterSetter) {
              pInfo.setterSlot = allocNullSlot();
            }
            meta.privateMethodSlots[decl] = pInfo;
            modCtx_.scopeTable.privateDecls[{entry.id, decl}] = pInfo;
          }

          if (ESTree::ClassBodyNode *body = ESTree::getClassBody(classNode)) {
            for (ESTree::Node &elem : body->_body) {
              if (auto *prop =
                      llvh::dyn_cast<ESTree::ClassPropertyNode>(&elem)) {
                if (prop->_computed) {
                  meta.computedKeySlots[prop] = allocNullSlot();
                }
              }
            }
          }

          entry.envSize = static_cast<uint32_t>(entry.slotDecls.size());
          meta.envSize = entry.envSize;
          modCtx_.scopeTable.primaryScopeID[classScope] = entry.id;
          modCtx_.scopeTable.scopes.push_back(std::move(entry));
          classMetaMap_[classNode] = &meta;

          parentStack.push_back(
              EnclosingScope{
                  meta.classScopeID, &modCtx_.scopeTable, meta.envDepth});
          classStack.push_back(classNode);
          return true;
        },
        [&](ESTree::Node *n) {
          if (!classStack.empty() && classStack.back() == n) {
            classStack.pop_back();
            parentStack.pop_back();
          }
        });
  }
  return !prepassFailed;
}

void DirectFuncEmitter::assignFixedRegisters() {
  const auto &scopes = semInfo_->getScopes();
  scratchEnd_ = wideMode_ ? 5 : 0;
  uint32_t nextFixed = scratchEnd_;

  // 1. Canonical short `r_args` FIRST so it is guaranteed < 256 (r5 in wide
  //    mode, never spills). Allocate whenever this function owns/reifies
  //    arguments rather than inheriting a parent's captured `argumentsSlot`
  //    (including debugger eval with `isArrowLike_ == true` when the enclosing
  //    function did not capture `arguments`, and non-arrow generator/async
  //    outers owning `$arguments`). GeneratorInner never reifies local
  //    arguments (its frame receives `(action, value)`).
  const bool hasInheritedArgsSlot =
      curCapturedState_.argumentsSlot.isValid() && !ownsArgumentsSlot_;
  if (!isGeneratorInner() && !hasInheritedArgsSlot &&
      (!isArrowLike_ || isEval_) &&
      (ownsArgumentsSlot_ || semInfo_->usesArguments ||
       semInfo_->containsArrowFunctionsUsingArguments ||
       (isEval_ && semInfo_->containsArrowFunctions))) {
    argsReg_ = nextFixed++;
    assert(argsReg_ <= UINT8_MAX && "canonical r_args must be < 256");
  }

  // In wide mode, reserve a dedicated short `constPrologue_` region and a
  // dedicated short temp pool right after scratch/`argsReg_` (all < 256),
  // before assigning fixed locals.
  if (wideMode_) {
    widePrologueStart_ = nextFixed;
    widePrologueNext_ = widePrologueStart_;
    widePrologueLimit_ = widePrologueStart_ + kWideProloguePoolSize;
    nextFixed = widePrologueLimit_;

    wideShortTempStart_ = nextFixed;
    wideShortTempEnd_ = wideShortTempStart_ + kWideShortTempPoolSize;
    nextFixed = wideShortTempEnd_;
    assert(
        wideShortTempEnd_ <= 256 &&
        "wide-mode short prologue + temp pools must stay < 256");

    shortFreeTemps_.clear();
    shortFreeTemps_.reserve(kWideShortTempPoolSize);
    for (uint32_t r = wideShortTempEnd_; r > wideShortTempStart_; --r) {
      shortFreeTemps_.push_back(r - 1);
    }
  } else {
    widePrologueStart_ = 0;
    widePrologueLimit_ = 0;
    widePrologueNext_ = 0;
    wideShortTempStart_ = 0;
    wideShortTempEnd_ = 0;
    shortFreeTemps_.clear();
  }

  localStart_ = nextFixed;

  // 2. Root environment register if S_root is materialized.
  if (materializeRoot_) {
    rootEnvReg_ = nextFixed++;
  }

  // 2b. Dedicated fixed registers for GeneratorInner (never spilled, never in
  //     freeTempRegs_, never aliased by loop temps).
  if (isGeneratorInner()) {
    actionReg_ = nextFixed++;
    valueReg_ = nextFixed++;
    genScratchReg_ = nextFixed++;
  }

  // 3. Dedicated `this` register for non-arrow, non-constructor functions that
  //    use `this`, capture it for inner arrows, or are non-arrow generator /
  //    async outers capturing `$this` into `genEnv`. Base and Derived class
  //    constructors and GeneratorInner read `this` via `thisSlot` in S_root.
  if (!isGeneratorInner() && !isArrowLike_ &&
      semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::None &&
      (isAnyGeneratorOuter() || semInfo_->usesThis ||
       semInfo_->containsArrowFunctions)) {
    thisReg_ = nextFixed++;
  }

  // 4. Global/eval program return register.
  if (isGlobalProgram_) {
    globalReturnReg_ = nextFixed++;
  }

  const bool isGenPair = isAnyGeneratorOuter() || isGeneratorInner();

  // 5. Dedicated per-loop environment and flag registers for capturing loops.
  for (const ESTree::Node *loopNode : loopPreOrder_) {
    LoopEnvInfo &info = loopEnvInfo_[loopNode];
    info.envReg = nextFixed++;
    info.outerEnvReg = (info.outerScopeID != kInvalidDirectScopeID)
        ? nextFixed++
        : kInvalidReg;
    info.scopedFirstReg =
        (info.kind == LoopEnvKind::ForScopedEnv) ? nextFixed++ : kInvalidReg;
  }

  // 6. Populate declStorage_ with pre-passed EnvSlot bindings, then assign
  //    uncaptured local registers (with sibling block-scope watermark reuse).
  declStorage_.clear();
  for (const auto &[decl, st] : envDeclStorage_) {
    declStorage_[decl] = st;
  }

  llvh::DenseMap<const sema::LexicalScope *, uint32_t> scopeEndReg;
  uint32_t maxLocalEnd = nextFixed;

  for (sema::LexicalScope *scope : scopes) {
    if (scopeOwner_.count(scope))
      continue;

    const bool forceAllEnv = materializeRoot_ &&
        (isGenPair || debugMode_ || semInfo_->hasLazyChildren ||
         scope->localEval);

    uint32_t localCursor = nextFixed;
    bool crossedSkipped = false;
    for (const sema::LexicalScope *p = scope->parentScope;
         p && p->parentFunction == semInfo_;
         p = p->parentScope) {
      auto it = scopeEndReg.find(p);
      if (it != scopeEndReg.end()) {
        localCursor =
            crossedSkipped ? std::max(it->second, maxLocalEnd) : it->second;
        break;
      }
      crossedSkipped = true;
    }
    if (crossedSkipped) {
      localCursor = std::max(localCursor, maxLocalEnd);
    }

    for (sema::Decl *decl : scope->decls) {
      if (!isAllocatableLocalDecl(decl, kw_))
        continue;
      if (materializeRoot_ && (forceAllEnv || decl->captured))
        continue;
      declStorage_[decl] = DeclStorage{
          DeclStorage::Kind::LocalReg, 0, localCursor++, kInvalidDirectScopeID};
    }

    scopeEndReg[scope] = localCursor;
    maxLocalEnd = std::max(maxLocalEnd, localCursor);
  }

  // 7. Assign uncaptured local registers and loop-carried registers for
  //    capturing loops.
  for (const ESTree::Node *loopNode : loopPreOrder_) {
    LoopEnvInfo &info = loopEnvInfo_[loopNode];
    for (sema::LexicalScope *scope : loopOwnedScopes_[loopNode]) {
      const bool forceAllEnv = isGenPair || debugMode_ ||
          semInfo_->hasLazyChildren || scope->localEval;
      uint32_t localCursor = maxLocalEnd;
      for (sema::Decl *decl : scope->decls) {
        if (!isAllocatableLocalDecl(decl, kw_))
          continue;
        if (forceAllEnv || decl->captured)
          continue;
        declStorage_[decl] = DeclStorage{
            DeclStorage::Kind::LocalReg,
            0,
            localCursor++,
            kInvalidDirectScopeID};
      }
      scopeEndReg[scope] = localCursor;
      maxLocalEnd = std::max(maxLocalEnd, localCursor);
    }

    info.forVarOuterStorage.clear();
    info.forVarOuterStorage.reserve(info.forVarCopies.size());
    for (const LoopEnvInfo::ForVarCopy &vc : info.forVarCopies) {
      if (vc.initialOuterStorage.kind == DeclStorage::Kind::EnvSlot &&
          vc.initialOuterStorage.scopeID != kInvalidDirectScopeID) {
        info.forVarOuterStorage.push_back(vc.initialOuterStorage);
        declStorage_[vc.decl] = vc.initialOuterStorage;
      } else {
        DeclStorage outerSt{
            DeclStorage::Kind::LocalReg,
            0,
            maxLocalEnd++,
            kInvalidDirectScopeID};
        info.forVarOuterStorage.push_back(outerSt);
        declStorage_[vc.decl] = outerSt;
      }
    }
    info.scopedCarryRegs.clear();
    info.scopedCarryRegs.reserve(info.scopedCarryDecls.size());
    for (size_t i = 0; i < info.scopedCarryDecls.size(); ++i) {
      info.scopedCarryRegs.push_back(maxLocalEnd++);
    }
  }

  if (isGeneratorInner()) {
    // GeneratorInner does NOT create a new root env; its incoming closure env
    // (`GetParentEnvironment(rootEnvReg_, 0)`) IS `genEnv` at depth D_gen ==
    // incomingEnvDepth_.
    curEnvDepth_ = incomingEnvDepth_;
    curEnvReg_ = rootEnvReg_;
    curDirectScopeID_ = rootDirectScopeID_;
    envStack_.push_back(
        ActiveEnvFrame{curEnvDepth_, rootEnvReg_, rootDirectScopeID_});
  } else if (materializeRoot_) {
    curEnvDepth_ = incomingEnvDepth_ + 1;
    curEnvReg_ = rootEnvReg_;
    curDirectScopeID_ = rootDirectScopeID_;
    envStack_.push_back(
        ActiveEnvFrame{curEnvDepth_, rootEnvReg_, rootDirectScopeID_});
  } else {
    curEnvDepth_ = incomingEnvDepth_;
    curEnvReg_ = kInvalidReg;
    curDirectScopeID_ = parentDirectScopeID_;
  }

  fixedLocalEnd_ = maxLocalEnd;
  nextReg_ = fixedLocalEnd_;
  if (!wideMode_ && nextReg_ > 256) {
    hitWideModeLimit_ = true;
  }
}

void DirectFuncEmitter::emitPrologue() {
  curLoc_ = getFuncSourceRange().Start;

  // 1. Materialize root environment if required.
  //    hasRootEnvPublished_ stays false during Create*Environment and its
  //    wide-mode spill store so every PC before root env exists gets envIdx=0.
  if (materializeRoot_) {
    if (incomingEnvDepth_ == 0) {
      emitCreateTopLevelEnvironment(rootEnvReg_, rootEnvSize_);
    } else if (rootEnvSize_ <= UINT8_MAX) {
      emitCreateFunctionEnvironment(rootEnvReg_, rootEnvSize_);
    } else {
      bool parentIsTemp = false;
      uint32_t parentTmp = getParentEnvReg(0, parentIsTemp);
      emitCreateEnvironment(rootEnvReg_, parentTmp, rootEnvSize_);
      if (parentIsTemp)
        freeTemp(parentTmp);
    }
    hasRootEnvPublished_ = true;
    curLexScope_ = (funcKind_ == DirectFuncKind::Regular && !isGlobalProgram_)
        ? semInfo_->getParameterScope()
        : semInfo_->getFunctionBodyScope();
    recordScopeTransitionDebugLoc();
  }

  // 2. Emit function-entry AsyncBreakCheck after root Create*Environment
  //    (+ wide spill + debug record) when DebugInfoSetting::ALL or
  //    emitAsyncBreakCheck is enabled.
  if (emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }

  // 3. Initialize canonical `r_args`.
  if (argsReg_ != kInvalidReg) {
    emitLoadConstUndefined(argsReg_);
    if (ownsArgumentsSlot_) {
      if (strictMode_) {
        emitReifyArgumentsStrict(argsReg_);
      } else {
        emitReifyArgumentsLoose(argsReg_);
      }
      assert(
          curCapturedState_.argumentsSlot.isValid() &&
          "argumentsSlot must be allocated when ownsArgumentsSlot_ is true");
      emitStoreToEnv(
          rootEnvReg_, curCapturedState_.argumentsSlot.slot, argsReg_);
    }
  }

  // 4. Initialize `this` and captured `new.target` BEFORE formal parameter
  //    default initializers and body declarations:
  //    - Base constructor: GetNewTarget -> GetById("prototype") ->
  //      NewObjectWithParent -> store into thisSlot -> instElemInitFunc.
  //    - Derived constructor: store Empty into thisSlot (so parameter defaults
  //      observe `this` TDZ and can invoke `super()`).
  //    - Regular function: LoadParam 0 / LoadThisNS (sloppy LoadThisNS is
  //      strictly AFTER root Environment publication + debug record under ALL).
  if (semInfo_->constructorKind == sema::FunctionInfo::ConstructorKind::Base) {
    uint32_t ntReg = allocTemp();
    emitGetNewTarget(ntReg);
    if (curCapturedState_.newTargetSlot.isValid() && materializeRoot_ &&
        curCapturedState_.newTargetSlot.envDepth == incomingEnvDepth_ + 1) {
      emitStoreToEnv(rootEnvReg_, curCapturedState_.newTargetSlot.slot, ntReg);
    }
    uint32_t protoReg = allocTemp();
    emitPropGetById(
        protoReg,
        ntReg,
        modCtx_.getOrAddIdentifierID("prototype"),
        /* tryGet */ false);
    freeTemp(ntReg);

    // OrdinaryCreateFromConstructor: if `new.target.prototype` is not an Object
    // (including `null`), fall back to `%Object.prototype%` (via `undefined`).
    DirectLabel protoOk;
    emitJmpTypeOfIsTo(
        protoOk,
        protoReg,
        TypeOfIsTypes{}.withObject(true).withFunction(true).getRaw());
    emitLoadConstUndefined(protoReg);
    bindLabel(protoOk);

    uint32_t thisObj = allocTemp();
    emitNewObjectWithParent(
        thisObj, protoReg, modCtx_.bm.addEmptyObjectShape());
    freeTemp(protoReg);

    assert(
        curCapturedState_.thisSlot.isValid() && materializeRoot_ &&
        curCapturedState_.thisSlot.envDepth == incomingEnvDepth_ + 1 &&
        "Base constructor must allocate thisSlot in root env");
    emitStoreToEnv(rootEnvReg_, curCapturedState_.thisSlot.slot, thisObj);

    if (curCapturedState_.clsInstElemInitSlot.isValid()) {
      emitCallInstanceElementsInit(thisObj);
    }
    freeTemp(thisObj);
  } else if (
      semInfo_->constructorKind ==
      sema::FunctionInfo::ConstructorKind::Derived) {
    assert(
        curCapturedState_.thisSlot.isValid() && materializeRoot_ &&
        curCapturedState_.thisSlot.envDepth == incomingEnvDepth_ + 1 &&
        "Derived constructor must allocate thisSlot in root env");
    uint32_t emptyTmp = allocTemp();
    emitLoadConstEmpty(emptyTmp);
    emitStoreToEnv(rootEnvReg_, curCapturedState_.thisSlot.slot, emptyTmp);
    freeTemp(emptyTmp);

    if (curCapturedState_.newTargetSlot.isValid() && materializeRoot_ &&
        curCapturedState_.newTargetSlot.envDepth == incomingEnvDepth_ + 1) {
      uint32_t ntTmp = allocTemp();
      emitGetNewTarget(ntTmp);
      emitStoreToEnv(rootEnvReg_, curCapturedState_.newTargetSlot.slot, ntTmp);
      freeTemp(ntTmp);
    }
  } else {
    if (thisReg_ != kInvalidReg) {
      if (strictMode_) {
        emitLoadParam(thisReg_, 0);
      } else {
        emitLoadThisNS(thisReg_);
      }
      if (curCapturedState_.thisSlot.isValid() && materializeRoot_ &&
          curCapturedState_.thisSlot.envDepth == incomingEnvDepth_ + 1) {
        emitStoreToEnv(rootEnvReg_, curCapturedState_.thisSlot.slot, thisReg_);
      }
    }
    if (!isArrowLike_ && curCapturedState_.newTargetSlot.isValid() &&
        materializeRoot_ &&
        curCapturedState_.newTargetSlot.envDepth == incomingEnvDepth_ + 1) {
      uint32_t ntTmp = allocTemp();
      emitGetNewTarget(ntTmp);
      emitStoreToEnv(rootEnvReg_, curCapturedState_.newTargetSlot.slot, ntTmp);
      freeTemp(ntTmp);
    }
  }

  // 5. Initialize globalReturnReg_ to undefined for Program / eval.
  if (globalReturnReg_ != kInvalidReg) {
    emitLoadConstUndefined(globalReturnReg_);
  }

  // 6. Formal parameters (including default, rest, and destructuring params).
  if (funcKind_ == DirectFuncKind::Regular && !isGlobalProgram_) {
    curLexScope_ = semInfo_->getParameterScope();
    recordScopeTransitionDebugLoc();
    emitParameters();
  }

  // 7. Function body scope declarations (global vars, var/let/const init,
  //    separate body `var` init from param when hasParameterExpressions, and
  //    hoisted function declarations).
  curLexScope_ = semInfo_->getFunctionBodyScope();
  recordScopeTransitionDebugLoc();
  emitScopeDeclarations(semInfo_->getFunctionBodyScope());
}

void DirectFuncEmitter::emitParameters() {
  // For non-simple parameter lists, initialize all parameter decls first to
  // Empty (TDZ) or undefined so default expressions referencing later params
  // observe TDZ / undefined accurately (ESTreeIRGen-func.cpp:1100-1131).
  if (!semInfo_->simpleParameterList) {
    uint32_t initTmp = allocTemp();
    if (enableTDZ_) {
      emitLoadConstEmpty(initTmp);
    } else {
      emitLoadConstUndefined(initTmp);
    }
    for (sema::Decl *decl : semInfo_->getParameterScope()->decls) {
      if (decl->kind != sema::Decl::Kind::Parameter)
        break;
      if (decl->name.getUnderlyingPointer() == kw_.identThis)
        continue;
      auto it = declStorage_.find(decl);
      if (it == declStorage_.end())
        continue;
      const DeclStorage &st = it->second;
      if (st.kind == DeclStorage::Kind::LocalReg) {
        if (enableTDZ_) {
          emitLoadConstEmpty(st.index);
        } else {
          emitLoadConstUndefined(st.index);
        }
      } else {
        bool envIsTemp = false;
        uint32_t envReg = loadEnvRegForDepth(st.envDepth, envIsTemp);
        emitStoreToEnv(envReg, st.index, initTmp);
        if (envIsTemp)
          freeTemp(envReg);
      }
      if (enableTDZ_) {
        curTdzState_[packPhysicalBindingID(st)] = TdzState::Uninit;
      }
    }
    freeTemp(initTmp);
  }

  uint32_t paramIndex = 0; // 0-based JS argument index; LoadParam takes +1.
  for (ESTree::Node &elem : ESTree::getParams(funcNode_)) {
    ScopedLocChange paramSlc(curLoc_, elem.getDebugLoc());
    ESTree::Node *param = &elem;
    ESTree::Node *init = nullptr;

    if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(param);
        idNode && idNode->_name == kw_.identThis) {
      continue;
    }

    if (auto *rest = llvh::dyn_cast<ESTree::RestElementNode>(param)) {
      uint32_t idxReg = allocTemp();
      emitLoadConstNumber(idxReg, static_cast<double>(paramIndex));
      uint32_t restReg = allocTemp();
      emitBuiltinCall(
          restReg, BuiltinMethod::HermesBuiltin_copyRestArgs, {idxReg});
      freeTemp(idxReg);
      emitDestructuringStore(rest->_argument, restReg, /* isDeclInit */ true);
      freeTemp(restReg);
      break;
    }

    if (auto *assign = llvh::dyn_cast<ESTree::AssignmentPatternNode>(param)) {
      param = assign->_left;
      init = assign->_right;
    }

    const uint32_t encodedIdx = paramIndex + 1;

    // Fast path for a simple uncaptured local parameter with no default.
    if (!init) {
      if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(param)) {
        const sema::Decl *decl = resolveIdentDecl(idNode);
        assert(decl && "parameter IdentifierNode must have a Decl");
        auto it = declStorage_.find(decl);
        if (it != declStorage_.end() &&
            it->second.kind == DeclStorage::Kind::LocalReg) {
          if (encodedIdx <= UINT8_MAX) {
            emitLoadParam(it->second.index, encodedIdx);
          } else {
            emitLoadParamLong(it->second.index, encodedIdx);
          }
          if (declObeysTDZ(decl)) {
            curTdzState_[packPhysicalBindingID(it->second)] = TdzState::DefInit;
          }
          ++paramIndex;
          continue;
        }
      }
    }

    uint32_t valReg = allocTemp();
    if (encodedIdx <= UINT8_MAX) {
      emitLoadParam(valReg, encodedIdx);
    } else {
      emitLoadParamLong(valReg, encodedIdx);
    }

    if (init) {
      Identifier nameHint{};
      if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(param)) {
        nameHint = Identifier::getFromPointer(idNode->_name);
      }
      emitOptionalInit(valReg, init, nameHint);
    }

    emitDestructuringStore(param, valReg, /* isDeclInit */ true);
    freeTemp(valReg);
    ++paramIndex;
  }
}

void DirectFuncEmitter::emitScopeDeclarations(sema::LexicalScope *scope) {
  if (!scope)
    return;

  uint32_t undefReg = kInvalidReg;
  auto getUndefReg = [this, &undefReg]() -> uint32_t {
    if (undefReg == kInvalidReg) {
      undefReg = allocTemp();
      emitLoadConstUndefined(undefReg);
    }
    return undefReg;
  };

  uint32_t emptyReg = kInvalidReg;
  auto getEmptyReg = [this, &emptyReg]() -> uint32_t {
    if (emptyReg == kInvalidReg) {
      emptyReg = allocTemp();
      emitLoadConstEmpty(emptyReg);
    }
    return emptyReg;
  };

  sema::LexicalScope *separateParamScope =
      (semInfo_->hasParameterExpressions &&
       scope == semInfo_->getFunctionBodyScope())
      ? semInfo_->getParameterScope()
      : nullptr;

  for (sema::Decl *decl : scope->decls) {
    if (decl->generic)
      continue;

    switch (decl->kind) {
      case sema::Decl::Kind::GlobalProperty: {
        uint32_t id =
            modCtx_.getOrAddIdentifierID(decl->name.getUnderlyingPointer());
        emitDeclareGlobalVar(id);
        break;
      }
      case sema::Decl::Kind::UndeclaredGlobalProperty:
      case sema::Decl::Kind::Parameter:
      case sema::Decl::Kind::FunctionExprName:
      case sema::Decl::Kind::ScopedFunction:
      case sema::Decl::Kind::TypedBuiltin:
      case sema::Decl::Kind::WithObject:
      case sema::Decl::Kind::PrivateField:
      case sema::Decl::Kind::PrivateMethod:
      case sema::Decl::Kind::PrivateGetter:
      case sema::Decl::Kind::PrivateSetter:
      case sema::Decl::Kind::PrivateGetterSetter:
        break;
      case sema::Decl::Kind::Var: {
        if (decl->special == sema::Decl::Special::Arguments)
          break;
        auto it = declStorage_.find(decl);
        if (it == declStorage_.end())
          break;

        // With parameter expressions, a body `var` matching a parameter name
        // is initialized from the parameter's binding (ES2026 10.2.11).
        const sema::Decl *matchingParam = nullptr;
        if (separateParamScope) {
          for (sema::Decl *param : separateParamScope->decls) {
            if (param->kind != sema::Decl::Kind::Parameter)
              break;
            if (param->name == decl->name) {
              matchingParam = param;
              break;
            }
          }
        }

        if (matchingParam) {
          ExprVal pv =
              emitDeclLoad(matchingParam, /* inhibitThrow */ false, kNoReg);
          bool pvIsTemp = false;
          uint32_t pvReg = materializeToReg(pv, pvIsTemp);
          emitDeclStore(decl, pvReg, /* isDeclInit */ true);
          if (pvIsTemp)
            freeTemp(pvReg);
        } else if (it->second.kind == DeclStorage::Kind::LocalReg) {
          emitLoadConstUndefined(it->second.index);
        } else {
          bool envIsTemp = false;
          uint32_t envReg = loadEnvRegForScope(
              it->second.scopeID, it->second.envDepth, envIsTemp);
          emitStoreToEnv(envReg, it->second.index, getUndefReg());
          if (envIsTemp)
            freeTemp(envReg);
        }
        break;
      }
      case sema::Decl::Kind::Let:
      case sema::Decl::Kind::Const:
      case sema::Decl::Kind::Class:
      case sema::Decl::Kind::Import:
      case sema::Decl::Kind::Catch:
      case sema::Decl::Kind::ES5Catch:
      case sema::Decl::Kind::ClassExprName: {
        auto it = declStorage_.find(decl);
        if (it == declStorage_.end())
          break;
        const bool tdz = declObeysTDZ(decl);
        if (it->second.kind == DeclStorage::Kind::LocalReg) {
          if (tdz) {
            emitLoadConstEmpty(it->second.index);
          } else {
            emitLoadConstUndefined(it->second.index);
          }
        } else {
          bool envIsTemp = false;
          uint32_t envReg = loadEnvRegForScope(
              it->second.scopeID, it->second.envDepth, envIsTemp);
          emitStoreToEnv(
              envReg, it->second.index, tdz ? getEmptyReg() : getUndefReg());
          if (envIsTemp)
            freeTemp(envReg);
        }
        if (tdz) {
          curTdzState_[packPhysicalBindingID(it->second)] = TdzState::Uninit;
          recordTdzAtPossibleThrow();
        }
        break;
      }
    }
  }

  if (emptyReg != kInvalidReg) {
    freeTemp(emptyReg);
  }
  if (undefReg != kInvalidReg) {
    freeTemp(undefReg);
  }

  // Emit hoisted FunctionDeclarations in this scope (including Annex B promoted
  // block function declarations storing to BOTH declaration and promoted decl).
  for (ESTree::FunctionDeclarationNode *fd : scope->hoistedFunctions) {
    auto *idNode = llvh::cast_or_null<ESTree::IdentifierNode>(fd->_id);
    Identifier name =
        idNode ? Identifier::getFromPointer(idNode->_name) : Identifier{};

    uint32_t closureReg = allocTemp();
    emitClosureForNode(closureReg, fd, name);
    if (idNode) {
      if (const sema::Decl *decl = semCtx_.getDeclarationDecl(idNode)) {
        emitDeclStore(decl, closureReg, /* isDeclInit */ true);
      }
      if (const sema::Decl *promoted = semCtx_.getPromotedDecl(idNode)) {
        emitDeclStore(promoted, closureReg, /* isDeclInit */ true);
      }
    }
    freeTemp(closureReg);
  }
}

void DirectFuncEmitter::emitEpilogue() {
  if (blockTerminated_ && !debugMode_ &&
      lastTerminatedPC_ == getCurrentLocation()) {
    return;
  }
  // Restore function root scope & closing-brace location so the synthesized
  // implicit Ret gets its own explicit debug record at address == retPC with
  // the outer function's envIdx (distinct from any inner block's last stmt).
  curLexScope_ = semInfo_->getFunctionBodyScope();
  const SMRange funcRange = getFuncSourceRange();
  SMLoc endLoc = SourceErrorManager::convertEndToLocation(funcRange);
  if (!endLoc.isValid()) {
    endLoc = funcRange.Start;
  }
  ScopedLocChange slc(curLoc_, endLoc);
  if (semInfo_->constructorKind != sema::FunctionInfo::ConstructorKind::None) {
    emitConstructorReturn(
        kInvalidReg, /* isUndefinedConst */ true, /* isReturningThis */ false);
  } else if (globalReturnReg_ != kInvalidReg) {
    emitRet(globalReturnReg_);
  } else {
    bool undefIsTemp = false;
    uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
    emitRet(undefReg);
    if (undefIsTemp)
      freeTemp(undefReg);
  }
}

std::vector<opcode_atom_t> DirectFuncEmitter::buildConstPrologue() const {
  BytecodeInstructionGenerator prologueGen;

  // Strict non-allocating allowlist ONLY (DESIGN-PRINCIPLES.md rule 5):
  // 1. GetGlobalObject
  if (globalObjReg_ != kInvalidReg) {
    assert(globalObjReg_ <= UINT8_MAX && "cached globalObjReg must be < 256");
    prologueGen.emitGetGlobalObject(static_cast<uint8_t>(globalObjReg_));
  }

  // 2. Valid short GetParentEnvironment (d < incomingEnvDepth_ && dst < 256)
  for (const auto &[delta, reg] : parentEnvPrologue_) {
    assert(
        delta < incomingEnvDepth_ &&
        "GetParentEnvironment depth must be < incomingEnvDepth_");
    assert(reg <= UINT8_MAX && "hoisted parentEnv reg must be < 256");
    prologueGen.emitGetParentEnvironment(static_cast<uint8_t>(reg), delta);
  }

  // 3. Non-allocating
  // LoadConst{Undefined,Null,True,False,Zero,UInt8,Int,Double}
  //    NEVER LoadConstString* (GC safepoint!) or LoadConstBigInt!
  for (const auto &[key, reg] : constPrologueEntries_) {
    assert(reg <= UINT8_MAX && "cached constant reg must be < 256");
    uint8_t dst = static_cast<uint8_t>(reg);
    switch (key.kind) {
      case DirectConstKey::Kind::Undefined:
        prologueGen.emitLoadConstUndefined(dst);
        break;
      case DirectConstKey::Kind::Null:
        prologueGen.emitLoadConstNull(dst);
        break;
      case DirectConstKey::Kind::False:
        prologueGen.emitLoadConstFalse(dst);
        break;
      case DirectConstKey::Kind::True:
        prologueGen.emitLoadConstTrue(dst);
        break;
      case DirectConstKey::Kind::Number:
        emitLoadConstNumberToGen(
            prologueGen, dst, llvh::BitsToDouble(key.bits));
        break;
      case DirectConstKey::Kind::EmptySentinel:
      case DirectConstKey::Kind::TombstoneSentinel:
        llvm_unreachable("invalid DirectConstKey kind in constPrologue_");
    }
  }

  assert(!prologueGen.hasEncodingError() && "constPrologue_ encoding error");
  return prologueGen.acquireBytecode();
}

void DirectFuncEmitter::updateTableOffset(
    uint32_t loc,
    uint32_t tableOffset,
    uint32_t instLoc) {
  const auto &opcodes = bcGen_.opcodes();
  assert(opcodes.size() > instLoc && "invalid switchimm offset");
  uint32_t rel = static_cast<uint32_t>(opcodes.size()) + tableOffset - instLoc;
  patchUInt32(loc, rel);
}

bool DirectFuncEmitter::finalizeBytecode(
    uint32_t &outFrameSize,
    uint32_t &outBytecodeSize) {
  // 1. Check widened uint64_t frameSize + CalleeExtraRegistersAtStart overflow
  //    and patch callArgFixups_ inside bodyOpcodes_ (before concatenation).
  const uint32_t maxBodyReg = nextReg_;
  const uint64_t outgoing = maxCallArgs_ > 0
      ? static_cast<uint64_t>(maxCallArgs_) +
          StackFrameLayout::CallerExtraRegistersAtEnd
      : 0;
  const uint64_t frameSize64 = static_cast<uint64_t>(maxBodyReg) + outgoing;

  const bool argCountOverflow = maxCallArgs_ > 0 &&
      StackFrameLayout::callerOutgoingRegisters(maxCallArgs_ - 1) == UINT32_MAX;
  const bool frameOverflow = frameSize64 > UINT32_MAX -
          static_cast<uint64_t>(StackFrameLayout::CalleeExtraRegistersAtStart);

  if (argCountOverflow || frameOverflow) {
    context_.getSourceErrorManager().error(
        getFuncSourceRange().Start,
        "Error encoding bytecode: frame size overflow");
    return false;
  }

  outFrameSize = static_cast<uint32_t>(frameSize64);

  if (!callArgFixups_.empty()) {
    const uint32_t lastArgReg =
        outFrameSize - StackFrameLayout::CallerExtraRegistersAtEnd - 1;
    for (const CallArgFixup &fixup : callArgFixups_) {
      patchUInt32(fixup.dstOperandOffset, lastArgReg - fixup.argIndex);
    }
  }

  // 2. Build constPrologue_ (P bytes) and concatenate
  //    finalOpcodes = constPrologue_ + bodyOpcodes_ (length P + B).
  std::vector<opcode_atom_t> prologueBytes = buildConstPrologue();
  const uint32_t P = static_cast<uint32_t>(prologueBytes.size());
  if (P > 0) {
    std::vector<opcode_atom_t> bodyBytes = bcGen_.acquireBytecode();
    auto &finalOpcodes = bcGen_.opcodesMut();
    finalOpcodes.reserve(P + bodyBytes.size());
    finalOpcodes.insert(
        finalOpcodes.end(),
        prologueBytes.data(),
        prologueBytes.data() + prologueBytes.size());
    finalOpcodes.insert(
        finalOpcodes.end(),
        bodyBytes.data(),
        bodyBytes.data() + bodyBytes.size());
  }

  // 3. Shift every HBCExceptionHandlerInfo::{start, end, target} by +P
  //    (sorted by descending nesting depth, preserving insertion order).
  std::sort(
      rawExceptionHandlers_.begin(),
      rawExceptionHandlers_.end(),
      [](const DirectExceptionHandler &a, const DirectExceptionHandler &b) {
        if (a.depth != b.depth)
          return a.depth > b.depth;
        return a.order < b.order;
      });
  exceptionHandlers_.clear();
  exceptionHandlers_.reserve(rawExceptionHandlers_.size());
  for (const DirectExceptionHandler &h : rawExceptionHandlers_) {
    if (h.start < h.end) {
      exceptionHandlers_.push_back(
          HBCExceptionHandlerInfo{h.start + P, h.end + P, h.target + P});
    }
  }

  // 4. Shift every DebugSourceLocation::address by +P (never shifting envIdx).
  for (DirectBatchTransaction::StagedDebugLocation &dl : debugLocations_) {
    dl.address += P;
  }

  // 5. While finalOpcodes.size() == P + B (BEFORE appending alignment padding
  //    or tables!), compute switch displacements in body coordinates and patch
  //    UIntSwitchImm / StringSwitchImm at instFinalOff = instBodyOff + P.
  auto &opcodes = bcGen_.opcodesMut();
  const uint32_t pPlusB = static_cast<uint32_t>(opcodes.size());

  std::vector<uint32_t> jumpTable;
  std::vector<StringSwitchTableCase> stringSwitchTable;

  for (const UIntSwitchRecord &rec : uintSwitches_) {
    uint32_t startOfTable = static_cast<uint32_t>(jumpTable.size());
    int32_t defaultDisp = static_cast<int32_t>(rec.defaultBodyOff) -
        static_cast<int32_t>(rec.instBodyOff);
    const uint32_t instFinalOff = rec.instBodyOff + P;
    patchUInt32(instFinalOff + 6, static_cast<uint32_t>(defaultDisp));
    for (uint32_t targetOff : rec.targetBodyOffs) {
      int32_t disp = static_cast<int32_t>(targetOff) -
          static_cast<int32_t>(rec.instBodyOff);
      jumpTable.push_back(static_cast<uint32_t>(disp));
    }
    assert(
        opcodes.size() == pPlusB &&
        "updateTableOffset must run before appending switch tables");
    updateTableOffset(
        instFinalOff + 2,
        static_cast<uint32_t>(startOfTable * sizeof(uint32_t)),
        instFinalOff);
  }

  for (const StringSwitchRecord &rec : stringSwitches_) {
    uint32_t startOfTable = static_cast<uint32_t>(stringSwitchTable.size());
    int32_t defaultDisp = static_cast<int32_t>(rec.defaultBodyOff) -
        static_cast<int32_t>(rec.instBodyOff);
    const uint32_t instFinalOff = rec.instBodyOff + P;
    uint32_t swIdx = modCtx_.bm.addStringSwitchImmInstr();
    patchUInt32(instFinalOff + 2, swIdx);
    patchUInt32(instFinalOff + 10, static_cast<uint32_t>(defaultDisp));
    for (const auto &[strID, targetOff] : rec.cases) {
      int32_t disp = static_cast<int32_t>(targetOff) -
          static_cast<int32_t>(rec.instBodyOff);
      stringSwitchTable.emplace_back(strID, static_cast<uint32_t>(disp));
    }
    assert(
        opcodes.size() == pPlusB &&
        "updateTableOffset must run before appending switch tables");
    updateTableOffset(
        instFinalOff + 6,
        static_cast<uint32_t>(
            jumpTable.size() * sizeof(uint32_t) +
            startOfTable * sizeof(StringSwitchTableCase)),
        instFinalOff);
  }

  // 6. Record FunctionHeader::BytecodeSizeInBytes = P + B (strictly excluding
  //    alignment padding and tables!) and append 4-byte-aligned jumpTable_
  //    followed by stringSwitchTable_.
  outBytecodeSize = pPlusB;

  if (!jumpTable.empty() || !stringSwitchTable.empty()) {
    static_assert(alignof(StringSwitchTableCase) == sizeof(uint32_t));
    uint32_t alignedOpcodes = llvh::alignTo<sizeof(uint32_t)>(outBytecodeSize);
    uint32_t stringSwitchStart = alignedOpcodes;
    if (!jumpTable.empty()) {
      uint32_t jumpTableBytes =
          static_cast<uint32_t>(jumpTable.size() * sizeof(uint32_t));
      stringSwitchStart += jumpTableBytes;
      opcodes.reserve(alignedOpcodes + jumpTableBytes);
      opcodes.resize(alignedOpcodes, 0);
      const auto *raw =
          reinterpret_cast<const opcode_atom_t *>(jumpTable.data());
      opcodes.insert(opcodes.end(), raw, raw + jumpTableBytes);
    }
    if (!stringSwitchTable.empty()) {
      uint32_t strTableBytes = static_cast<uint32_t>(
          stringSwitchTable.size() * sizeof(StringSwitchTableCase));
      opcodes.reserve(stringSwitchStart + strTableBytes);
      opcodes.resize(stringSwitchStart, 0);
      const auto *raw =
          reinterpret_cast<const opcode_atom_t *>(stringSwitchTable.data());
      opcodes.insert(opcodes.end(), raw, raw + strTableBytes);
    }
  }

  if (bcGen_.hasEncodingError() || encodingOverflow_) {
    context_.getSourceErrorManager().error(
        getFuncSourceRange().Start, "Error encoding bytecode");
    return false;
  }

  return true;
}

uint32_t DirectFuncEmitter::countExpectedArgumentsIncludingThis() const {
  if (isGeneratorInner())
    return 3; // this, action, value
  if (funcKind_ != DirectFuncKind::Regular)
    return 1;
  return countExpectedParamsIncludingThis(funcNode_, kw_, isGlobalProgram_);
}

FunctionHeader DirectFuncEmitter::buildFunctionHeader(
    uint32_t frameSize,
    uint32_t bytecodeSize) {
  uint32_t nameID = 0;
  if (modCtx_.options.stripFunctionNames) {
    nameID = modCtx_.getOrAddIdentifierID(kDirectStrippedFunctionName);
  } else if (originalName_.isValid()) {
    nameID = modCtx_.getOrAddStringID(originalName_.getUnderlyingPointer());
  } else {
    nameID = modCtx_.getOrAddStringID(llvh::StringRef(""));
  }

  uint32_t loopDepth =
      std::min<uint32_t>(semInfo_->maxLoopDepth, sema::kMaxFunctionLoopDepth);

  FunctionHeader header{
      bytecodeSize,
      countExpectedArgumentsIncludingThis(),
      loopDepth,
      frameSize,
      /* numberRegCount */ 0,
      /* nonPtrRegCount */ 0,
      nameID,
      nextReadCacheIdx_,
      nextWriteCacheIdx_,
      nextPrivateNameCacheIdx_};

  if (isGeneratorInner()) {
    header.flags.setProhibitInvoke(
        static_cast<uint8_t>(ProhibitInvoke::Construct));
    header.flags.setKind(static_cast<uint8_t>(FuncKind::Normal));
  } else {
    header.flags.setProhibitInvoke(
        static_cast<uint8_t>(computeDirectProhibitInvoke(
            funcKind_, funcNode_, semInfo_, isArrowLike_)));
    header.flags.setKind(
        static_cast<uint8_t>(computeDirectFuncKind(funcNode_)));
  }
  header.flags.setStrictMode(strictMode_);
  header.flags.setHasExceptionHandler(!exceptionHandlers_.empty());
  return header;
}

// === TDZ lattice helpers ===

bool DirectFuncEmitter::declObeysTDZ(const sema::Decl *decl) const {
  if (!enableTDZ_ || !decl)
    return false;
  if (sema::Decl::isKindTDZ(decl->kind) ||
      decl->kind == sema::Decl::Kind::ClassExprName ||
      decl->kind == sema::Decl::Kind::Catch) {
    return true;
  }
  if (decl->kind == sema::Decl::Kind::Parameter && decl->scope &&
      decl->scope->parentFunction &&
      !decl->scope->parentFunction->simpleParameterList) {
    return true;
  }
  return false;
}

void DirectFuncEmitter::joinTdzState(TdzStateMap &dst, const TdzStateMap &src) {
  for (auto &kv : dst) {
    auto it = src.find(kv.first);
    if (it == src.end()) {
      kv.second = TdzState::MaybeInit;
    } else if (kv.second != it->second) {
      kv.second = TdzState::MaybeInit;
    }
  }
  for (const auto &kv : src) {
    if (!dst.count(kv.first)) {
      dst[kv.first] = TdzState::MaybeInit;
    }
  }
}

void DirectFuncEmitter::degradeUninitToMaybeInit(TdzStateMap &map) {
  for (auto &kv : map) {
    if (kv.second == TdzState::Uninit) {
      kv.second = TdzState::MaybeInit;
    }
  }
}

void DirectFuncEmitter::recordTdzAtPossibleThrow() {
  if (!enableTDZ_ || !surroundingTry_)
    return;
  for (SurroundingTry *t = surroundingTry_; t != nullptr; t = t->outer) {
    if (t->skipCatchTdzMerge)
      continue;
    if (!t->hasCatchTdzEntry) {
      t->catchTdzState = curTdzState_;
      t->hasCatchTdzEntry = true;
    } else {
      joinTdzState(t->catchTdzState, curTdzState_);
    }
  }
}

void DirectFuncEmitter::emitTdzUninitThrow(
    const sema::Decl *decl,
    bool isWrite,
    uint32_t dstReg) {
  SMLoc diagLoc = curLoc_.isValid() ? curLoc_ : getFuncSourceRange().Start;
  if (diagLoc.isValid() && !inWithFallback_) {
    stageDiag(
        context_.getCodeGenerationSettings().test262
            ? SourceErrorManager::DK_Warning
            : SourceErrorManager::DK_Error,
        diagLoc,
        SMRange{},
        llvh::Twine(
            isWrite ? "TDZ violation: writing to uninitialized variable '"
                    : "TDZ violation: reading from uninitialized variable '") +
            decl->name.str() + "'");
  }
  uint32_t emptyTmp = allocTemp();
  emitLoadConstEmpty(emptyTmp);
  emitThrowIfEmpty(dstReg, emptyTmp);
  freeTemp(emptyTmp);
}

// === Register allocation and ExprVal materialization ===

uint32_t DirectFuncEmitter::allocTemp() {
  uint32_t r = 0;
  if (wideMode_ && !shortFreeTemps_.empty()) {
    r = shortFreeTemps_.pop_back_val();
  } else if (!freeTempRegs_.empty()) {
    r = freeTempRegs_.pop_back_val();
  } else {
    r = nextReg_++;
    if (!wideMode_ && r >= 256) {
      hitWideModeLimit_ = true;
      return 0;
    }
  }
  if (LLVM_UNLIKELY(gen_)) {
    pushLiveTempReg(r);
    clearRegWritten(r);
  }
  return r;
}

void DirectFuncEmitter::freeTemp(uint32_t r) {
  if (hitWideModeLimit_)
    return;
  if (LLVM_UNLIKELY(gen_)) {
    clearRegWritten(r);
    popLiveTempReg(r);
  }
#ifndef NDEBUG
  assert(
      !prologueRegs_.count(r) &&
      "Cannot free immutable prologue-cached register");
#endif
  if (wideMode_ && r >= wideShortTempStart_ && r < wideShortTempEnd_) {
    assert(
        shortFreeTemps_.size() < kWideShortTempPoolSize &&
        "Double-free of wide-mode short temp register");
    shortFreeTemps_.push_back(r);
    return;
  }
  assert(r >= fixedLocalEnd_ && "Cannot free fixed local register as temp");
  assert(r < nextReg_ && "Freeing out-of-range temp register");
  freeTempRegs_.push_back(r);
}

uint32_t DirectFuncEmitter::allocPrologueReg() {
  uint32_t r = 0;
  if (wideMode_) {
    assert(
        widePrologueNext_ < widePrologueLimit_ &&
        "wide-mode prologue pool exhausted");
    r = widePrologueNext_++;
  } else {
    r = nextReg_++;
  }
  assert(r <= UINT8_MAX && "prologue-cached register must be < 256");
#ifndef NDEBUG
  prologueRegs_.insert(r);
#endif
  return r;
}

uint32_t DirectFuncEmitter::tryGetCachedConstReg(const ExprVal &val) {
  if (val.kind != ExprVal::Kind::Const)
    return kInvalidReg;
  // NEVER cache strings (LoadConstString* is a GC safepoint!).
  if (val.constKind == ExprVal::ConstKind::String)
    return kInvalidReg;

  DirectConstKey key{};
  switch (val.constKind) {
    case ExprVal::ConstKind::Undefined:
      key = DirectConstKey::makeUndefined();
      break;
    case ExprVal::ConstKind::Null:
      key = DirectConstKey::makeNull();
      break;
    case ExprVal::ConstKind::Bool:
      key = DirectConstKey::makeBool(val.boolVal);
      break;
    case ExprVal::ConstKind::Number:
      key = DirectConstKey::makeNumber(val.numVal);
      break;
    case ExprVal::ConstKind::String:
      return kInvalidReg;
  }

  auto it = constCache_.find(key);
  if (it != constCache_.end())
    return it->second;

  // Cache when inside a loop (curLoopDepth_ > 0) OR on the second occurrence in
  // the function.
  const bool shouldCache =
      (curLoopDepth_ > 0) || !constSeenOnce_.insert(key).second;
  if (!shouldCache || !canAllocConstCacheReg())
    return kInvalidReg;

  uint32_t reg = allocPrologueReg();
  constCache_[key] = reg;
  constPrologueEntries_.emplace_back(key, reg);
  return reg;
}

uint32_t DirectFuncEmitter::getConstReg(const ExprVal &val, bool &outIsTemp) {
  return materializeToReg(val, outIsTemp, kNoReg);
}

uint32_t DirectFuncEmitter::getGlobalObjectReg(bool &outIsTemp) {
  if (globalObjReg_ != kInvalidReg) {
    outIsTemp = false;
    return globalObjReg_;
  }
  if (canAllocGlobalObjCacheReg()) {
    globalObjReg_ = allocPrologueReg();
    outIsTemp = false;
    return globalObjReg_;
  }
  uint32_t r = allocTemp();
  emitGetGlobalObject(r);
  outIsTemp = true;
  return r;
}

uint32_t DirectFuncEmitter::getParentEnvReg(
    uint8_t parentDelta,
    bool &outIsTemp) {
  assert(
      parentDelta < incomingEnvDepth_ &&
      "GetParentEnvironment depth must be < incomingEnvDepth_");
  auto it = parentEnvCache_.find(parentDelta);
  if (it != parentEnvCache_.end()) {
    outIsTemp = false;
    return it->second;
  }
  if (canAllocParentEnvCacheReg()) {
    uint32_t reg = allocPrologueReg();
    parentEnvCache_[parentDelta] = reg;
    parentEnvPrologue_.emplace_back(parentDelta, reg);
    outIsTemp = false;
    return reg;
  }
  uint32_t envReg = allocTemp();
  emitGetParentEnvironment(envReg, parentDelta);
  outIsTemp = true;
  return envReg;
}

void DirectFuncEmitter::releaseVal(const ExprVal &val) {
  if (val.isTemp && val.reg != kInvalidReg) {
    assert(!val.isImmutable && "Cannot free immutable cached register");
    freeTemp(val.reg);
  }
}

uint32_t DirectFuncEmitter::chooseDst(uint32_t dstReg, bool &dstIsTemp) {
  if (dstReg != kNoReg) {
#ifndef NDEBUG
    if (!hitWideModeLimit_) {
      assert(
          !prologueRegs_.count(dstReg) &&
          "Cannot pass immutable prologue register as destination");
    }
#endif
    dstIsTemp = false;
    return dstReg;
  }
  dstIsTemp = true;
  return allocTemp();
}

uint32_t DirectFuncEmitter::materializeToReg(
    const ExprVal &val,
    bool &outIsTemp,
    uint32_t preferredDst) {
  switch (val.kind) {
    case ExprVal::Kind::Reg:
    case ExprVal::Kind::This:
      outIsTemp = val.isTemp;
      return val.reg;
    case ExprVal::Kind::Const: {
      if (preferredDst == kNoReg) {
        uint32_t cached = tryGetCachedConstReg(val);
        if (cached != kInvalidReg) {
          outIsTemp = false;
          return cached;
        }
      }
      uint32_t dst = chooseDst(preferredDst, outIsTemp);
      emitMaterializeInto(val, dst);
      return dst;
    }
    case ExprVal::Kind::Void: {
      if (preferredDst == kNoReg) {
        return getConstReg(ExprVal::makeUndefined(), outIsTemp);
      }
      uint32_t dst = chooseDst(preferredDst, outIsTemp);
      emitLoadConstUndefined(dst);
      return dst;
    }
    case ExprVal::Kind::Arguments:
      llvm_unreachable("Arguments ExprVal must be materialized before reg use");
  }
  llvm_unreachable("invalid ExprVal::Kind");
}

void DirectFuncEmitter::emitMaterializeInto(const ExprVal &val, uint32_t dst) {
#ifndef NDEBUG
  if (!hitWideModeLimit_) {
    assert(
        !prologueRegs_.count(dst) &&
        "Cannot overwrite immutable prologue register");
  }
#endif
  switch (val.kind) {
    case ExprVal::Kind::Reg:
    case ExprVal::Kind::This:
      if (val.reg != dst) {
        emitMov(dst, val.reg);
      }
      return;
    case ExprVal::Kind::Const:
      // For wide destinations (MovLong 9B vs LoadConst+MovLong 11-19B) or
      // multi-byte numeric constants (LoadConstInt 6B / LoadConstDouble 10B),
      // prefer copying from a cached short prologue register when eligible.
      if (val.constKind != ExprVal::ConstKind::String) {
        bool preferCached = (dst > UINT8_MAX);
        if (!preferCached && val.constKind == ExprVal::ConstKind::Number) {
          double d = val.numVal;
          bool isSmallShort = !(d == 0.0 && std::signbit(d)) &&
              ((d == 0.0) ||
               (d >= 0.0 && d <= UINT8_MAX &&
                static_cast<double>(static_cast<uint8_t>(d)) == d));
          preferCached = !isSmallShort;
        }
        if (preferCached) {
          uint32_t cached = tryGetCachedConstReg(val);
          if (cached != kInvalidReg) {
            emitMov(dst, cached);
            return;
          }
        }
      }
      switch (val.constKind) {
        case ExprVal::ConstKind::Undefined:
          emitLoadConstUndefined(dst);
          return;
        case ExprVal::ConstKind::Null:
          emitLoadConstNull(dst);
          return;
        case ExprVal::ConstKind::Bool:
          if (val.boolVal) {
            emitLoadConstTrue(dst);
          } else {
            emitLoadConstFalse(dst);
          }
          return;
        case ExprVal::ConstKind::Number:
          emitLoadConstNumber(dst, val.numVal);
          return;
        case ExprVal::ConstKind::String: {
          uint32_t strID = modCtx_.getOrAddStringID(val.strVal);
          emitLoadConstStringByID(dst, strID);
          return;
        }
      }
      llvm_unreachable("invalid ExprVal::ConstKind");
    case ExprVal::Kind::Void:
      emitLoadConstUndefined(dst);
      return;
    case ExprVal::Kind::Arguments:
      llvm_unreachable("Arguments ExprVal cannot be materialized directly");
  }
}

ExprVal DirectFuncEmitter::copyToTemp(const ExprVal &val) {
  uint32_t tmp = allocTemp();
  emitMaterializeInto(val, tmp);
  return ExprVal::makeReg(tmp, /* isTemp */ true);
}

void DirectFuncEmitter::emitLoadConstNumber(uint32_t dst, double val) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  recordDebugLoc(/* canThrow */ false);
  emitLoadConstNumberToGen(bcGen_, rDst, val);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitLoadConstStringByID(uint32_t dst, uint32_t strID) {
  if (strID <= UINT16_MAX) {
    emitLoadConstString(dst, strID);
  } else {
    emitLoadConstStringLongIndex(dst, strID);
  }
}

// === Environments, globals, and closures ===

void DirectFuncEmitter::emitCreateInnerLoopEnv(
    uint32_t envReg,
    uint32_t envSize) {
  if (curEnvReg_ != kInvalidReg) {
    emitCreateEnvironment(envReg, curEnvReg_, envSize);
  } else if (curEnvDepth_ > 0) {
    // S_root was unmaterialized, so fetch parent environment from closure.
    bool parentIsTemp = false;
    uint32_t parentTmp = getParentEnvReg(0, parentIsTemp);
    emitCreateEnvironment(envReg, parentTmp, envSize);
    if (parentIsTemp)
      freeTemp(parentTmp);
  } else {
    emitCreateTopLevelEnvironment(envReg, envSize);
  }
}

void DirectFuncEmitter::emitCreateSiblingLoopEnv(
    uint32_t envReg,
    uint32_t envSize) {
  // The top of envStack_ is the sibling `outerEnv`; parent is the frame below
  // it (keeping currentScopingInfo() pointing to `outerEnv` during
  // CreateEnvironment + wide spill).
  if (envStack_.size() >= 2) {
    uint32_t parentEnvReg = envStack_[envStack_.size() - 2].envReg;
    emitCreateEnvironment(envReg, parentEnvReg, envSize);
  } else if (incomingEnvDepth_ > 0) {
    bool parentIsTemp = false;
    uint32_t parentTmp = getParentEnvReg(0, parentIsTemp);
    emitCreateEnvironment(envReg, parentTmp, envSize);
    if (parentIsTemp)
      freeTemp(parentTmp);
  } else {
    emitCreateTopLevelEnvironment(envReg, envSize);
  }
}

void DirectFuncEmitter::pushActiveEnv(
    uint32_t envDepth,
    uint32_t envReg,
    DirectScopeID scopeID) {
  envStack_.push_back(ActiveEnvFrame{envDepth, envReg, scopeID});
  curEnvDepth_ = envDepth;
  curEnvReg_ = envReg;
  curDirectScopeID_ = scopeID;
  recordScopeTransitionDebugLoc();
}

void DirectFuncEmitter::replaceTopActiveEnv(
    uint32_t envDepth,
    uint32_t envReg,
    DirectScopeID scopeID) {
  assert(!envStack_.empty() && "replaceTopActiveEnv on empty envStack_");
  envStack_.back() = ActiveEnvFrame{envDepth, envReg, scopeID};
  curEnvDepth_ = envDepth;
  curEnvReg_ = envReg;
  curDirectScopeID_ = scopeID;
  recordScopeTransitionDebugLoc();
}

void DirectFuncEmitter::popActiveEnv() {
  assert(!envStack_.empty() && "popActiveEnv on empty envStack_");
  envStack_.pop_back();
  if (!envStack_.empty()) {
    const ActiveEnvFrame &top = envStack_.back();
    curEnvDepth_ = top.envDepth;
    curEnvReg_ = top.envReg;
    curDirectScopeID_ = top.directScopeID;
  } else {
    curEnvDepth_ = incomingEnvDepth_;
    curEnvReg_ = kInvalidReg;
    curDirectScopeID_ = parentDirectScopeID_;
  }
  recordScopeTransitionDebugLoc();
}

const sema::Decl *DirectFuncEmitter::resolveIdentDecl(
    ESTree::IdentifierNode *id) const {
  if (const sema::Decl *d = semCtx_.getExpressionDecl(id))
    return d;
  return semCtx_.getDeclarationDecl(id);
}

EnvSlotRef DirectFuncEmitter::lookupOuterDecl(const sema::Decl *decl) {
  auto cached = outerDeclCache_.find(decl);
  if (cached != outerDeclCache_.end())
    return cached->second;

  const DirectScopeTable *tbl = parentScopeTable_;
  DirectScopeID sid = parentDirectScopeID_;
  while (tbl && sid != kInvalidDirectScopeID) {
    auto it = tbl->declSlots.find({sid, decl});
    if (it != tbl->declSlots.end()) {
      const auto *entry = tbl->getScopeEntry(sid);
      assert(entry && "DirectScopeID must resolve to valid ScopeEntry");
      EnvSlotRef ref{entry->envDepth, it->second};
      outerDeclCache_[decl] = ref;
      return ref;
    }
    const auto *entry = tbl->getScopeEntry(sid);
    if (!entry)
      break;
    sid = entry->parentID;
    tbl = entry->parentTable;
  }

  llvm_unreachable("Captured outer Decl not found in DirectScopeTable");
}

DirectPrivateSlotInfo DirectFuncEmitter::lookupPrivateSlotInfo(
    const sema::Decl *decl) {
  // 1. Check active same-function environments (e.g. computed keys inside this
  //    class or a nested class).
  for (auto it = envStack_.rbegin(), e = envStack_.rend(); it != e; ++it) {
    auto pit = modCtx_.scopeTable.privateDecls.find({it->directScopeID, decl});
    if (pit != modCtx_.scopeTable.privateDecls.end()) {
      return pit->second;
    }
  }

  // 2. Check cached outer lookup.
  auto cached = outerPrivateCache_.find(decl);
  if (cached != outerPrivateCache_.end()) {
    return cached->second;
  }

  // 3. Walk enclosing materialized scopes via DirectScopeTable parent links.
  const DirectScopeTable *tbl = parentScopeTable_;
  DirectScopeID sid = parentDirectScopeID_;
  while (tbl && sid != kInvalidDirectScopeID) {
    auto pit = tbl->privateDecls.find({sid, decl});
    if (pit != tbl->privateDecls.end()) {
      outerPrivateCache_[decl] = pit->second;
      return pit->second;
    }
    const auto *entry = tbl->getScopeEntry(sid);
    if (!entry)
      break;
    sid = entry->parentID;
    tbl = entry->parentTable;
  }

  llvm_unreachable(
      "Private method/accessor Decl not found in DirectScopeTable");
}

uint32_t DirectFuncEmitter::loadEnvRegForDepth(
    uint32_t targetDepth,
    bool &outIsTemp) {
  // Check active same-function environments first (zero GetEnvironment walk!).
  for (auto it = envStack_.rbegin(), e = envStack_.rend(); it != e; ++it) {
    if (it->envDepth == targetDepth) {
      outIsTemp = false;
      return it->envReg;
    }
  }
  assert(
      targetDepth > 0 && targetDepth <= incomingEnvDepth_ &&
      "targetDepth must be a visible materialized environment");
  uint32_t parentDelta = incomingEnvDepth_ - targetDepth;
  if (parentDelta > UINT8_MAX) {
    stageError(
        curLoc_.isValid() ? curLoc_ : getFuncSourceRange().Start,
        "Variable environment is out-of-reach");
    outIsTemp = false;
    return 0;
  }
  return getParentEnvReg(static_cast<uint8_t>(parentDelta), outIsTemp);
}

uint32_t DirectFuncEmitter::loadEnvRegForScope(
    DirectScopeID scopeID,
    uint32_t targetDepth,
    bool &outIsTemp) {
  if (scopeID != kInvalidDirectScopeID) {
    for (auto it = envStack_.rbegin(), e = envStack_.rend(); it != e; ++it) {
      if (it->directScopeID == scopeID) {
        assert(
            it->envDepth == targetDepth &&
            "active env frame depth mismatch for DirectScopeID");
        outIsTemp = false;
        return it->envReg;
      }
    }
  }
  return loadEnvRegForDepth(targetDepth, outIsTemp);
}

void DirectFuncEmitter::getClosureParentEnvMetadata(
    uint32_t &outIncomingEnvDepth,
    DirectScopeID &outParentDirectScopeID,
    const DirectScopeTable *&outParentScopeTable) const {
  if (curEnvReg_ != kInvalidReg) {
    outIncomingEnvDepth = curEnvDepth_;
    outParentDirectScopeID = curDirectScopeID_;
    outParentScopeTable = &modCtx_.scopeTable;
  } else if (incomingEnvDepth_ > 0) {
    outIncomingEnvDepth = incomingEnvDepth_;
    outParentDirectScopeID = parentDirectScopeID_;
    outParentScopeTable = parentScopeTable_;
  } else {
    outIncomingEnvDepth = 0;
    outParentDirectScopeID = kInvalidDirectScopeID;
    outParentScopeTable = nullptr;
  }
}

DirectFuncEmitter::ClosureParentEnv DirectFuncEmitter::getClosureParentEnv() {
  ClosureParentEnv res{};
  getClosureParentEnvMetadata(
      res.incomingEnvDepth, res.parentDirectScopeID, res.parentScopeTable);
  if (curEnvReg_ != kInvalidReg) {
    // Current function materialized an environment.
    res.envReg = curEnvReg_;
    res.envIsTemp = false;
  } else if (incomingEnvDepth_ > 0) {
    // Intermediate non-materializing function: forward parent environment via
    // GetParentEnvironment 0.
    res.envReg = getParentEnvReg(0, res.envIsTemp);
  } else {
    // No enclosing environment at all: pass undefined to CreateClosure.
    res.envReg = getConstReg(ExprVal::makeUndefined(), res.envIsTemp);
  }
  return res;
}

void DirectFuncEmitter::emitLoadFromEnv(
    uint32_t dst,
    uint32_t envReg,
    uint32_t slot) {
  if (slot > UINT16_MAX) {
    encodingOverflow_ = true;
    return;
  }
  if (slot <= UINT8_MAX) {
    emitLoadFromEnvironment(dst, envReg, slot);
  } else {
    emitLoadFromEnvironmentL(dst, envReg, slot);
  }
}

void DirectFuncEmitter::emitStoreToEnv(
    uint32_t envReg,
    uint32_t slot,
    uint32_t valReg) {
  if (slot > UINT16_MAX) {
    encodingOverflow_ = true;
    return;
  }
  if (slot <= UINT8_MAX) {
    emitStoreToEnvironment(envReg, slot, valReg);
  } else {
    emitStoreToEnvironmentL(envReg, slot, valReg);
  }
}

ExprVal DirectFuncEmitter::emitDeclLoad(
    const sema::Decl *decl,
    bool inhibitThrow,
    uint32_t dstReg) {
  // 1. Global property.
  if (sema::Decl::isKindGlobal(decl->kind)) {
    bool tryGet = (decl->kind == sema::Decl::Kind::UndeclaredGlobalProperty) &&
        !inhibitThrow;
    bool globIsTemp = false;
    uint32_t globReg = getGlobalObjectReg(globIsTemp);
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    uint32_t id =
        modCtx_.getOrAddIdentifierID(decl->name.getUnderlyingPointer());
    emitPropGetById(dst, globReg, id, tryGet);
    if (globIsTemp)
      freeTemp(globReg);
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // 2. Special `arguments` object (matching ESTreeIRGen-expr.cpp:3272-3280).
  if (decl->special == sema::Decl::Special::Arguments) {
    if (useCapturedArguments(decl)) {
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForDepth(
          curCapturedState_.argumentsSlot.envDepth, envIsTemp);
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitLoadFromEnv(dst, envReg, curCapturedState_.argumentsSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);
      return ExprVal::makeReg(dst, dstIsTemp);
    }
    assert(argsReg_ != kInvalidReg && "argsReg_ must be allocated");
    if (strictMode_) {
      emitReifyArgumentsStrict(argsReg_);
    } else {
      emitReifyArgumentsLoose(argsReg_);
    }
    if (dstReg != kNoReg && dstReg != argsReg_) {
      emitMov(dstReg, argsReg_);
      return ExprVal::makeReg(dstReg, /* isTemp */ false);
    }
    return ExprVal::makeReg(argsReg_, /* isTemp */ false);
  }

  // 3. Same-function Decl (local reg or env slot).
  auto it = declStorage_.find(decl);
  if (it != declStorage_.end()) {
    const DeclStorage &st = it->second;
    const bool tdz = declObeysTDZ(decl);
    TdzState tdzState = TdzState::DefInit;
    if (tdz) {
      auto tdzIt = curTdzState_.find(packPhysicalBindingID(st));
      tdzState =
          (tdzIt != curTdzState_.end()) ? tdzIt->second : TdzState::MaybeInit;
    }

    if (tdz && tdzState == TdzState::Uninit) {
      bool dstIsTemp = false;
      uint32_t dst = chooseDst(dstReg, dstIsTemp);
      emitTdzUninitThrow(decl, /* isWrite */ false, dst);
      return ExprVal::makeReg(dst, dstIsTemp);
    }

    if (st.kind == DeclStorage::Kind::LocalReg) {
      if (tdz && tdzState == TdzState::MaybeInit) {
        bool dstIsTemp = false;
        uint32_t dst = chooseDst(dstReg, dstIsTemp);
        emitThrowIfEmpty(dst, st.index);
        return ExprVal::makeReg(dst, dstIsTemp);
      }
      if (dstReg != kNoReg && dstReg != st.index) {
        emitMov(dstReg, st.index);
        return ExprVal::makeReg(dstReg, /* isTemp */ false);
      }
      return ExprVal::makeReg(st.index, /* isTemp */ false);
    }

    bool envIsTemp = false;
    uint32_t envReg = loadEnvRegForScope(st.scopeID, st.envDepth, envIsTemp);
    const bool needTdzCheck = tdz && tdzState == TdzState::MaybeInit;
    bool dstIsTemp = false;
    uint32_t dst = chooseDst(dstReg, dstIsTemp);
    if (needTdzCheck && dstReg != kNoReg && isUserLocalReg(dstReg)) {
      uint32_t tmp = allocTemp();
      emitLoadFromEnv(tmp, envReg, st.index);
      if (envIsTemp)
        freeTemp(envReg);
      emitThrowIfEmpty(dst, tmp);
      freeTemp(tmp);
    } else {
      emitLoadFromEnv(dst, envReg, st.index);
      if (envIsTemp)
        freeTemp(envReg);
      if (needTdzCheck) {
        emitThrowIfEmpty(dst, dst);
      }
    }
    return ExprVal::makeReg(dst, dstIsTemp);
  }

  // 4. Outer-function captured Decl (always runtime ThrowIfEmpty if TDZ).
  EnvSlotRef ref = lookupOuterDecl(decl);
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(ref.envDepth, envIsTemp);
  const bool needTdzCheck = declObeysTDZ(decl);
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  if (needTdzCheck && dstReg != kNoReg && isUserLocalReg(dstReg)) {
    uint32_t tmp = allocTemp();
    emitLoadFromEnv(tmp, envReg, ref.slot);
    if (envIsTemp)
      freeTemp(envReg);
    emitThrowIfEmpty(dst, tmp);
    freeTemp(tmp);
  } else {
    emitLoadFromEnv(dst, envReg, ref.slot);
    if (envIsTemp)
      freeTemp(envReg);
    if (needTdzCheck) {
      emitThrowIfEmpty(dst, dst);
    }
  }
  return ExprVal::makeReg(dst, dstIsTemp);
}

void DirectFuncEmitter::emitDeclStore(
    const sema::Decl *decl,
    uint32_t valReg,
    bool isDeclInit) {
  // 1. Global property.
  if (sema::Decl::isKindGlobal(decl->kind)) {
    bool tryPut = (decl->kind == sema::Decl::Kind::UndeclaredGlobalProperty) &&
        strictMode_;
    bool globIsTemp = false;
    uint32_t globReg = getGlobalObjectReg(globIsTemp);
    uint32_t id =
        modCtx_.getOrAddIdentifierID(decl->name.getUnderlyingPointer());
    emitPropPutById(globReg, valReg, id, tryPut);
    if (globIsTemp)
      freeTemp(globReg);
    return;
  }

  auto it = declStorage_.find(decl);
  const bool isSameFunc = (it != declStorage_.end());

  // 2. On non-initialization writes, enforce TDZ BEFORE constness (ES spec:
  //    RHS -> TDZ ReferenceError -> const TypeError).
  if (!isDeclInit) {
    if (declObeysTDZ(decl)) {
      if (isSameFunc) {
        const DeclStorage &st = it->second;
        auto tdzIt = curTdzState_.find(packPhysicalBindingID(st));
        TdzState tdzState =
            (tdzIt != curTdzState_.end()) ? tdzIt->second : TdzState::MaybeInit;
        if (tdzState == TdzState::Uninit) {
          uint32_t chk = allocTemp();
          emitTdzUninitThrow(decl, /* isWrite */ true, chk);
          freeTemp(chk);
        } else if (tdzState == TdzState::MaybeInit) {
          uint32_t chk = allocTemp();
          if (st.kind == DeclStorage::Kind::LocalReg) {
            emitThrowIfEmpty(chk, st.index);
          } else {
            bool envIsTemp = false;
            uint32_t envReg =
                loadEnvRegForScope(st.scopeID, st.envDepth, envIsTemp);
            emitLoadFromEnv(chk, envReg, st.index);
            if (envIsTemp)
              freeTemp(envReg);
            emitThrowIfEmpty(chk, chk);
          }
          freeTemp(chk);
        }
      } else {
        EnvSlotRef ref = lookupOuterDecl(decl);
        bool envIsTemp = false;
        uint32_t envReg = loadEnvRegForDepth(ref.envDepth, envIsTemp);
        uint32_t chk = allocTemp();
        emitLoadFromEnv(chk, envReg, ref.slot);
        if (envIsTemp)
          freeTemp(envReg);
        emitThrowIfEmpty(chk, chk);
        freeTemp(chk);
      }
    }

    sema::Decl::Constness constness = sema::Decl::getKindConstness(decl->kind);
    if (constness == sema::Decl::Constness::Always ||
        (strictMode_ && constness == sema::Decl::Constness::StrictModeOnly)) {
      std::string msg =
          "assignment to constant variable '" + decl->name.str().str() + "'";
      emitThrowTypeError(msg);
      return;
    }
    if (constness == sema::Decl::Constness::StrictModeOnly) {
      // Sloppy FunctionExprName assignment is a silent no-op.
      return;
    }
  }

  // 3. Same-function Decl.
  if (isSameFunc) {
    const DeclStorage &st = it->second;
    if (st.kind == DeclStorage::Kind::LocalReg) {
      if (st.index != valReg) {
        emitMov(st.index, valReg);
      }
    } else {
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForScope(st.scopeID, st.envDepth, envIsTemp);
      emitStoreToEnv(envReg, st.index, valReg);
      if (envIsTemp)
        freeTemp(envReg);
    }
    if (isDeclInit && declObeysTDZ(decl)) {
      curTdzState_[packPhysicalBindingID(st)] = TdzState::DefInit;
      recordTdzAtPossibleThrow();
    }
    return;
  }

  // 4. Outer-function captured Decl.
  EnvSlotRef ref = lookupOuterDecl(decl);
  bool envIsTemp = false;
  uint32_t envReg = loadEnvRegForDepth(ref.envDepth, envIsTemp);
  emitStoreToEnv(envReg, ref.slot, valReg);
  if (envIsTemp)
    freeTemp(envReg);
}

void DirectFuncEmitter::emitPropGetById(
    uint32_t dst,
    uint32_t obj,
    uint32_t id,
    bool tryGet) {
  uint8_t cacheIdx = acquireReadCacheIdx();
  if (tryGet) {
    if (id <= UINT8_MAX) {
      emitTryGetByIdShort(dst, obj, cacheIdx, id);
    } else if (id <= UINT16_MAX) {
      emitTryGetById(dst, obj, cacheIdx, id);
    } else {
      emitTryGetByIdLong(dst, obj, cacheIdx, id);
    }
  } else {
    if (id <= UINT8_MAX) {
      emitGetByIdShort(dst, obj, cacheIdx, id);
    } else if (id <= UINT16_MAX) {
      emitGetById(dst, obj, cacheIdx, id);
    } else {
      emitGetByIdLong(dst, obj, cacheIdx, id);
    }
  }
}

void DirectFuncEmitter::emitPropPutById(
    uint32_t obj,
    uint32_t val,
    uint32_t id,
    bool tryPut) {
  uint8_t cacheIdx = acquireWriteCacheIdx();
  if (tryPut) {
    if (strictMode_) {
      emitTryPutByIdStrict(obj, val, cacheIdx, id);
    } else {
      emitTryPutByIdLoose(obj, val, cacheIdx, id);
    }
  } else {
    if (strictMode_) {
      if (id <= UINT16_MAX) {
        emitPutByIdStrict(obj, val, cacheIdx, id);
      } else {
        emitPutByIdStrictLong(obj, val, cacheIdx, id);
      }
    } else {
      if (id <= UINT16_MAX) {
        emitPutByIdLoose(obj, val, cacheIdx, id);
      } else {
        emitPutByIdLooseLong(obj, val, cacheIdx, id);
      }
    }
  }
}

void DirectFuncEmitter::emitPropDefineOwnById(
    uint32_t obj,
    uint32_t val,
    uint32_t id) {
  uint8_t cacheIdx = acquireWriteCacheIdx();
  if (id <= UINT16_MAX) {
    emitDefineOwnById(obj, val, cacheIdx, id);
  } else {
    emitDefineOwnByIdLong(obj, val, cacheIdx, id);
  }
}

uint32_t DirectFuncEmitter::reserveChildForNode(
    ESTree::FunctionLikeNode *fn,
    Identifier nameHint,
    EnvSlotRef homeObjectSlot,
    ESTree::Node *parentNode,
    uint32_t childIncomingDepth,
    DirectScopeID childParentScopeID,
    const DirectScopeTable *childParentTable) {
  const std::pair<const void *, uint8_t> childKey{
      fn, static_cast<uint8_t>(DirectFuncKind::Regular)};
  auto it = compiledChildIDs_.find(childKey);
  if (it != compiledChildIDs_.end()) {
    return it->second;
  }

  DirectCapturedState childCaptured{};
  if (fn->getSemInfo()->arrow) {
    childCaptured = curCapturedState_;
  } else {
    childCaptured.homeObjectSlot = fn->isAsyncGeneratorBody
        ? curCapturedState_.homeObjectSlot
        : homeObjectSlot;
    childCaptured.clsConstructorSlot = curCapturedState_.clsConstructorSlot;
    childCaptured.clsInstElemInitSlot = curCapturedState_.clsInstElemInitSlot;
  }

  auto *bodyBlock = ESTree::getBlockStatement(fn);
  const bool isLazyStub = (bodyBlock && bodyBlock->isLazyFunctionBody);

  DirectPendingFunc pending{};
  pending.kind = DirectFuncKind::Regular;
  if (!isLazyStub) {
    if (ESTree::isAsync(fn)) {
      pending.genRole = DirectGenRole::AsyncOuter;
    } else if (ESTree::isGenerator(fn)) {
      pending.genRole = DirectGenRole::GeneratorOuter;
    }
  }
  pending.funcNode = fn;
  pending.parentNode = parentNode;
  pending.originalName = nameHint;
  pending.incomingEnvDepth = childIncomingDepth;
  pending.parentDirectScopeID = childParentScopeID;
  pending.parentScopeTable = childParentTable;
  pending.incomingCapturedState = childCaptured;
  pending.isGlobalProgram = false;
  pending.isLazyStub = isLazyStub;
  uint32_t childFuncID = modCtx_.reserveChildFunction(std::move(pending));
  compiledChildIDs_[childKey] = childFuncID;
  return childFuncID;
}

void DirectFuncEmitter::emitClosureForNode(
    uint32_t dst,
    ESTree::FunctionLikeNode *fn,
    Identifier nameHint,
    EnvSlotRef homeObjectSlot,
    ESTree::Node *parentNode) {
  ClosureParentEnv parentEnv = getClosureParentEnv();
  uint32_t childFuncID = reserveChildForNode(
      fn,
      nameHint,
      homeObjectSlot,
      parentNode,
      parentEnv.incomingEnvDepth,
      parentEnv.parentDirectScopeID,
      parentEnv.parentScopeTable);

  if (childFuncID <= UINT16_MAX) {
    emitCreateClosure(dst, parentEnv.envReg, childFuncID);
  } else {
    emitCreateClosureLongIndex(dst, parentEnv.envReg, childFuncID);
  }

  if (parentEnv.envIsTemp) {
    freeTemp(parentEnv.envReg);
  }
}

uint8_t DirectFuncEmitter::acquireReadCacheIdx() {
  if (LLVM_UNLIKELY(nextReadCacheIdx_ == PROPERTY_CACHING_DISABLED)) {
    return PROPERTY_CACHING_DISABLED;
  }
  return nextReadCacheIdx_++;
}

uint8_t DirectFuncEmitter::acquireWriteCacheIdx() {
  if (LLVM_UNLIKELY(nextWriteCacheIdx_ == PROPERTY_CACHING_DISABLED)) {
    return PROPERTY_CACHING_DISABLED;
  }
  return nextWriteCacheIdx_++;
}

uint8_t DirectFuncEmitter::acquirePrivateNameCacheIdx() {
  if (LLVM_UNLIKELY(nextPrivateNameCacheIdx_ == PROPERTY_CACHING_DISABLED)) {
    return PROPERTY_CACHING_DISABLED;
  }
  return nextPrivateNameCacheIdx_++;
}

// === Labels, branch fixups, and SurroundingTry ===

DirectFuncEmitter::ScopedLabel::ScopedLabel(
    DirectFuncEmitter &emitter,
    ESTree::LabelDecorationBase *node,
    DirectLabel *breakTarget,
    DirectLabel *continueTarget,
    bool isClosingLoop)
    : emitter_(emitter) {
  if (node && node->isLabelIndexSet()) {
    idx_ = node->getLabelIndex();
    assert(idx_ < emitter_.labels_.size() && "labelIndex out of range");
    prev_ = emitter_.labels_[idx_];
    const uint32_t baseDepth =
        emitter_.surroundingTry_ ? emitter_.surroundingTry_->cleanupDepth : 0;
    GotoLabel gl{};
    gl.breakTarget = breakTarget;
    gl.continueTarget = continueTarget;
    gl.surroundingTry = emitter_.surroundingTry_;
    gl.labelIndex = idx_;
    gl.breakCleanupDepth = baseDepth;
    gl.continueCleanupDepth = isClosingLoop ? baseDepth + 1 : baseDepth;
    emitter_.labels_[idx_] = gl;
    active_ = true;
  }
}

DirectFuncEmitter::ScopedLabel::~ScopedLabel() {
  if (active_) {
    if (LLVM_UNLIKELY(emitter_.gen_ && !emitter_.hitWideModeLimit_)) {
      emitter_.resolveGenTransferLabel(idx_);
    }
    emitter_.labels_[idx_] = prev_;
  }
}

void DirectFuncEmitter::bindLabel(DirectLabel &label) {
  assert(label.offset == DirectLabel::kUnbound && "DirectLabel bound twice");
  uint32_t cur = getCurrentLocation();
  label.offset = cur;
  label.boundLexScope = curLexScope_;
  label.boundDirectScopeID = curDirectScopeID_;
  label.boundEnvReg = curEnvReg_;
  for (uint32_t instLoc : label.patchList) {
    patchAddr32(instLoc, cur);
  }
  label.patchList.clear();
  blockTerminated_ = false;
  // Branch targets carry an explicit entry-state DebugSourceLocation so no
  // preceding block's envIdx or gap leaks across control-flow merges (except
  // inside ScopedSyntheticGenCode, where synthetic labels emit line=0 gaps).
  recordDebugLoc(/* canThrow */ false, /* forceValid */ !inSyntheticGenCode_);
}

void DirectFuncEmitter::emitJmpTo(DirectLabel &target) {
  if (target.offset != DirectLabel::kUnbound) {
    if (emitAsyncBreakCheck_) {
      emitAsyncBreakCheck();
    }
    recordDebugLoc(/* canThrow */ false);
    int32_t rel = static_cast<int32_t>(target.offset) -
        static_cast<int32_t>(getCurrentLocation());
    if (rel >= INT8_MIN && rel <= INT8_MAX) {
      bcGen_.emitJmp(rel);
    } else {
      bcGen_.emitJmpLong(rel);
    }
    lastTerminatedPC_ = getCurrentLocation();
    return;
  }
  recordDebugLoc(/* canThrow */ false);
  uint32_t instLoc = bcGen_.emitJmpLong(0);
  target.patchList.push_back(instLoc);
  lastTerminatedPC_ = getCurrentLocation();
}

void DirectFuncEmitter::emitCondJmp1(
    Operator shortOp,
    Operator longOp,
    DirectLabel &target,
    uint32_t r1) {
  if (target.offset != DirectLabel::kUnbound && emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  recordDebugLoc(/* canThrow */ false);
  if (target.offset != DirectLabel::kUnbound) {
    int32_t rel = static_cast<int32_t>(target.offset) -
        static_cast<int32_t>(getCurrentLocation());
    if (rel >= INT8_MIN && rel <= INT8_MAX) {
      bcGen_.emitJumpOpCode(shortOp);
      bcGen_.emitAddr8(rel);
      bcGen_.emitReg8(s1);
    } else {
      bcGen_.emitJumpOpCode(longOp);
      bcGen_.emitAddr32(rel);
      bcGen_.emitReg8(s1);
    }
    return;
  }
  uint32_t instLoc = bcGen_.emitJumpOpCode(longOp);
  bcGen_.emitAddr32(0);
  bcGen_.emitReg8(s1);
  target.patchList.push_back(instLoc);
}

void DirectFuncEmitter::emitCondJmp2(
    Operator shortOp,
    Operator longOp,
    DirectLabel &target,
    uint32_t r1,
    uint32_t r2) {
  if (target.offset != DirectLabel::kUnbound && emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  uint8_t s2 = shortIn(r2, s);
  const bool canThrow =
      (shortOp != JStrictEqualOp && shortOp != JStrictNotEqualOp);
  recordDebugLoc(canThrow, canThrow);
  if (target.offset != DirectLabel::kUnbound) {
    int32_t rel = static_cast<int32_t>(target.offset) -
        static_cast<int32_t>(getCurrentLocation());
    if (rel >= INT8_MIN && rel <= INT8_MAX) {
      bcGen_.emitJumpOpCode(shortOp);
      bcGen_.emitAddr8(rel);
      bcGen_.emitReg8(s1);
      bcGen_.emitReg8(s2);
    } else {
      bcGen_.emitJumpOpCode(longOp);
      bcGen_.emitAddr32(rel);
      bcGen_.emitReg8(s1);
      bcGen_.emitReg8(s2);
    }
    return;
  }
  uint32_t instLoc = bcGen_.emitJumpOpCode(longOp);
  bcGen_.emitAddr32(0);
  bcGen_.emitReg8(s1);
  bcGen_.emitReg8(s2);
  target.patchList.push_back(instLoc);
}

void DirectFuncEmitter::emitJmpTypeOfIsTo(
    DirectLabel &target,
    uint32_t reg,
    uint16_t typesRaw) {
  if (target.offset != DirectLabel::kUnbound && emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }
  uint8_t s = 0;
  uint8_t s1 = shortIn(reg, s);
  recordDebugLoc(/* canThrow */ false);
  if (target.offset != DirectLabel::kUnbound) {
    int32_t rel = static_cast<int32_t>(target.offset) -
        static_cast<int32_t>(getCurrentLocation());
    if (rel >= INT8_MIN && rel <= INT8_MAX) {
      bcGen_.emitJmpTypeOfIs(rel, s1, typesRaw);
    } else {
      bcGen_.emitJmpTypeOfIsLong(rel, s1, typesRaw);
    }
    return;
  }
  uint32_t instLoc = bcGen_.emitJmpTypeOfIsLong(0, s1, typesRaw);
  target.patchList.push_back(instLoc);
}

void DirectFuncEmitter::emitJmpBuiltinIsNotTo(
    DirectLabel &target,
    BuiltinMethod::Enum builtinIdx,
    uint32_t valReg) {
  if (target.offset != DirectLabel::kUnbound && emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }
  uint8_t s = 0;
  uint8_t sVal = shortIn(valReg, s);
  recordDebugLoc(/* canThrow */ false);
  const uint8_t bIdx = static_cast<uint8_t>(builtinIdx);
  if (target.offset != DirectLabel::kUnbound) {
    int32_t rel = static_cast<int32_t>(target.offset) -
        static_cast<int32_t>(getCurrentLocation());
    if (rel >= INT8_MIN && rel <= INT8_MAX) {
      bcGen_.emitJmpBuiltinIsNot(rel, bIdx, sVal);
    } else {
      bcGen_.emitJmpBuiltinIsNotLong(rel, bIdx, sVal);
    }
    return;
  }
  uint32_t instLoc = bcGen_.emitJmpBuiltinIsNotLong(0, bIdx, sVal);
  target.patchList.push_back(instLoc);
}

void DirectFuncEmitter::patchUInt32(uint32_t byteOff, uint32_t val) {
  auto &opcodes = bcGen_.opcodesMut();
  assert(byteOff + 4 <= opcodes.size() && "patchUInt32 out of bounds");
  llvh::support::endian::write32le(&opcodes[byteOff], val);
}

// === Debug location & scoping helpers ===

llvh::Optional<DebugScopingInfo> DirectFuncEmitter::currentScopingInfo() const {
  if (!debugMode_)
    return llvh::None;
  if (!hasRootEnvPublished_ || curEnvReg_ == kInvalidReg || !curLexScope_)
    return llvh::None;
  return DebugScopingInfo::forRegister(
      curEnvReg_, curLexScope_->idxInParentFunction, curDirectScopeID_);
}

void DirectFuncEmitter::recordDebugLoc(
    bool canThrow,
    bool forceValid,
    SMLoc explicitLoc) {
  if (LLVM_LIKELY(debugSetting_ == DebugInfoSetting::NONE))
    return;
  if (debugSetting_ == DebugInfoSetting::THROWING && !canThrow)
    return;

  SMLoc loc = explicitLoc.isValid() ? explicitLoc : curLoc_;
  if (debugSetting_ == DebugInfoSetting::THROWING) {
    if (!loc.isValid()) {
      loc = getFuncSourceRange().Start;
    }
    if (!loc.isValid())
      return;
    uint32_t addr = getCurrentLocation();
    DirectBatchTransaction::StagedDebugLocation entry{addr, loc, 0, llvh::None};
    if (!debugLocations_.empty() && debugLocations_.back().address == addr) {
      debugLocations_.back() = entry;
    } else {
      debugLocations_.push_back(entry);
    }
    hasEmittedDebugLoc_ = true;
    lastLocWasValid_ = true;
    return;
  }

  // SOURCE_MAP and ALL:
  if (debugMode_ && !inSyntheticGenCode_ && !loc.isValid() &&
      (forceValid || canThrow)) {
    loc = getFuncSourceRange().Start;
  }

  uint32_t addr = getCurrentLocation();
  if (loc.isValid()) {
    DirectBatchTransaction::StagedDebugLocation entry{
        addr, loc, statementCount_, currentScopingInfo()};
    if (!debugLocations_.empty() && debugLocations_.back().address == addr) {
      debugLocations_.back() = entry;
    } else {
      debugLocations_.push_back(entry);
    }
    hasEmittedDebugLoc_ = true;
    lastLocWasValid_ = true;
  } else if (hasEmittedDebugLoc_ && lastLocWasValid_) {
    // Emit a line=0 invalid-location gap on non-pause located->unlocated
    // transitions (matching ISel.cpp:630-634).
    DirectBatchTransaction::StagedDebugLocation gap{
        addr, SMLoc{}, 0, llvh::None};
    if (!debugLocations_.empty() && debugLocations_.back().address == addr) {
      debugLocations_.back() = gap;
    } else {
      debugLocations_.push_back(gap);
    }
    lastLocWasValid_ = false;
  }
}

void DirectFuncEmitter::recordScopeTransitionDebugLoc() {
  if (!debugMode_)
    return;
  recordDebugLoc(/* canThrow */ false, /* forceValid */ true);
}

void DirectFuncEmitter::emitDeclareGlobalVar(uint32_t id) {
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitDeclareGlobalVar(id);
}

offset_t DirectFuncEmitter::emitMovLong(uint32_t dst, uint32_t src) {
  markRegWritten(dst);
  recordDebugLoc(/* canThrow */ false);
  return bcGen_.emitMovLong(dst, src);
}

// === Wide-mode-safe register spilling & HBC instruction emitters ===

uint8_t DirectFuncEmitter::shortIn(uint32_t reg, uint8_t &nextScratch) {
  if (reg <= UINT8_MAX)
    return static_cast<uint8_t>(reg);
  if (hitWideModeLimit_)
    return 0;
  assert(wideMode_ && "register >= 256 outside wide mode");
  assert(nextScratch < scratchEnd_ && "wide-mode scratch register overflow");
  uint8_t s = nextScratch++;
  recordDebugLoc(/* canThrow */ false);
  bcGen_.emitMovLong(s, reg);
  return s;
}

uint8_t DirectFuncEmitter::shortOut(
    uint32_t dst,
    uint8_t &nextScratch,
    PendingSpill &out) {
#ifndef NDEBUG
  if (!hitWideModeLimit_) {
    assert(
        !prologueRegs_.count(dst) &&
        "Cannot write to immutable prologue-cached register");
  }
#endif
  markRegWritten(dst);
  if (dst <= UINT8_MAX)
    return static_cast<uint8_t>(dst);
  if (hitWideModeLimit_)
    return 0;
  assert(wideMode_ && "register >= 256 outside wide mode");
  assert(nextScratch < scratchEnd_ && "wide-mode scratch register overflow");
  uint8_t s = nextScratch++;
  // Write-only: NO prior MovLong reload!
  out = PendingSpill{dst, s, true};
  return s;
}

uint8_t DirectFuncEmitter::shortInOut(
    uint32_t reg,
    uint8_t &nextScratch,
    PendingSpill &out) {
#ifndef NDEBUG
  if (!hitWideModeLimit_) {
    assert(
        !prologueRegs_.count(reg) &&
        "Cannot pass immutable prologue-cached register as InOut");
  }
#endif
  markRegWritten(reg);
  if (reg <= UINT8_MAX)
    return static_cast<uint8_t>(reg);
  if (hitWideModeLimit_)
    return 0;
  assert(wideMode_ && "register >= 256 outside wide mode");
  assert(nextScratch < scratchEnd_ && "wide-mode scratch register overflow");
  uint8_t s = nextScratch++;
  recordDebugLoc(/* canThrow */ false);
  bcGen_.emitMovLong(s, reg);
  out = PendingSpill{reg, s, true};
  return s;
}

void DirectFuncEmitter::flushSpill(const PendingSpill &sp) {
  if (sp.active) {
    recordDebugLoc(/* canThrow */ false);
    bcGen_.emitMovLong(sp.wideReg, sp.scratchReg);
  }
}

void DirectFuncEmitter::emitMov(uint32_t dst, uint32_t src) {
#ifndef NDEBUG
  if (!hitWideModeLimit_) {
    assert(
        !prologueRegs_.count(dst) &&
        "Cannot Mov into immutable prologue-cached register");
  }
#endif
  markRegWritten(dst);
  if (dst == src)
    return;
  recordDebugLoc(/* canThrow */ false);
  if (dst <= UINT8_MAX && src <= UINT8_MAX) {
    static_assert(
        !inst::isExtOpCode(inst::OpCode::Mov),
        "Mov must be in the first level");
    uint8_t buf[3] = {
        static_cast<uint8_t>(MovOp),
        static_cast<uint8_t>(dst),
        static_cast<uint8_t>(src)};
    bcGen_.appendBytes(buf, 3);
  } else {
    bcGen_.emitMovLong(dst, src);
  }
}

void DirectFuncEmitter::emitOp0(uint32_t spec) {
  startInst(spec);
  uint8_t buf[1] = {static_cast<uint8_t>(spec)};
  bcGen_.appendBytes(buf, 1);
}

void DirectFuncEmitter::emitIn1(uint32_t spec, uint32_t r1) {
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  startInst(spec);
  uint8_t buf[2] = {static_cast<uint8_t>(spec), s1};
  bcGen_.appendBytes(buf, 2);
}

void DirectFuncEmitter::emitOut1(uint32_t spec, uint32_t dst) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  startInst(spec);
  uint8_t buf[2] = {static_cast<uint8_t>(spec), rDst};
  bcGen_.appendBytes(buf, 2);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1Imm(uint32_t spec, uint32_t dst, uint32_t a1) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  size_t len = 2 +
      RawBCGen::putSizedUInt(
                   buf + 2, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1Imm2(
    uint32_t spec,
    uint32_t dst,
    uint32_t a1,
    uint32_t a2) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  size_t len = 2;
  len += RawBCGen::putSizedUInt(
      buf + len, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  len += RawBCGen::putSizedUInt(
      buf + len, a2, static_cast<uint8_t>((spec >> 24) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1Imm3(
    uint32_t spec,
    uint32_t dst,
    uint32_t a1,
    uint32_t a2,
    uint32_t a3) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  size_t len = 2;
  len += RawBCGen::putSizedUInt(
      buf + len, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  len += RawBCGen::putSizedUInt(
      buf + len, a2, static_cast<uint8_t>((spec >> 24) & 0xF));
  len += RawBCGen::putSizedUInt(
      buf + len, a3, static_cast<uint8_t>((spec >> 28) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In1(uint32_t spec, uint32_t dst, uint32_t src) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rSrc = shortIn(src, s);
  startInst(spec);
  uint8_t buf[3] = {static_cast<uint8_t>(spec), rDst, rSrc};
  bcGen_.appendBytes(buf, 3);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In1Imm(
    uint32_t spec,
    uint32_t dst,
    uint32_t src,
    uint32_t a1) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rSrc = shortIn(src, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  buf[2] = rSrc;
  size_t len = 3 +
      RawBCGen::putSizedUInt(
                   buf + 3, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In1Imm2(
    uint32_t spec,
    uint32_t dst,
    uint32_t src,
    uint32_t a1,
    uint32_t a2) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rSrc = shortIn(src, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  buf[2] = rSrc;
  size_t len = 3;
  len += RawBCGen::putSizedUInt(
      buf + len, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  len += RawBCGen::putSizedUInt(
      buf + len, a2, static_cast<uint8_t>((spec >> 24) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In2(
    uint32_t spec,
    uint32_t dst,
    uint32_t a,
    uint32_t b) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rA = shortIn(a, s);
  uint8_t rB = shortIn(b, s);
  startInst(spec);
  uint8_t buf[4] = {static_cast<uint8_t>(spec), rDst, rA, rB};
  bcGen_.appendBytes(buf, 4);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In2Imm(
    uint32_t spec,
    uint32_t dst,
    uint32_t a,
    uint32_t b,
    uint32_t a1) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rA = shortIn(a, s);
  uint8_t rB = shortIn(b, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rDst;
  buf[2] = rA;
  buf[3] = rB;
  size_t len = 4 +
      RawBCGen::putSizedUInt(
                   buf + 4, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  bcGen_.appendBytes(buf, len);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitOut1In3(
    uint32_t spec,
    uint32_t dst,
    uint32_t a,
    uint32_t b,
    uint32_t c) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rA = shortIn(a, s);
  uint8_t rB = shortIn(b, s);
  uint8_t rC = shortIn(c, s);
  startInst(spec);
  uint8_t buf[5] = {static_cast<uint8_t>(spec), rDst, rA, rB, rC};
  bcGen_.appendBytes(buf, 5);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitIn2Imm(
    uint32_t spec,
    uint32_t r1,
    uint32_t r2,
    uint32_t a1) {
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  uint8_t s2 = shortIn(r2, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = s1;
  buf[2] = s2;
  size_t len = 3 +
      RawBCGen::putSizedUInt(
                   buf + 3, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  bcGen_.appendBytes(buf, len);
}

void DirectFuncEmitter::emitIn2Imm2(
    uint32_t spec,
    uint32_t r1,
    uint32_t r2,
    uint32_t a1,
    uint32_t a2) {
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  uint8_t s2 = shortIn(r2, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = s1;
  buf[2] = s2;
  size_t len = 3;
  len += RawBCGen::putSizedUInt(
      buf + len, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  len += RawBCGen::putSizedUInt(
      buf + len, a2, static_cast<uint8_t>((spec >> 24) & 0xF));
  bcGen_.appendBytes(buf, len);
}

void DirectFuncEmitter::emitIn3(
    uint32_t spec,
    uint32_t r1,
    uint32_t r2,
    uint32_t r3) {
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  uint8_t s2 = shortIn(r2, s);
  uint8_t s3 = shortIn(r3, s);
  startInst(spec);
  uint8_t buf[4] = {static_cast<uint8_t>(spec), s1, s2, s3};
  bcGen_.appendBytes(buf, 4);
}

void DirectFuncEmitter::emitIn4Imm(
    uint32_t spec,
    uint32_t r1,
    uint32_t r2,
    uint32_t r3,
    uint32_t r4,
    uint32_t a1) {
  uint8_t s = 0;
  uint8_t s1 = shortIn(r1, s);
  uint8_t s2 = shortIn(r2, s);
  uint8_t s3 = shortIn(r3, s);
  uint8_t s4 = shortIn(r4, s);
  startInst(spec);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = s1;
  buf[2] = s2;
  buf[3] = s3;
  buf[4] = s4;
  size_t len = 5 +
      RawBCGen::putSizedUInt(
                   buf + 5, a1, static_cast<uint8_t>((spec >> 20) & 0xF));
  bcGen_.appendBytes(buf, len);
}

void DirectFuncEmitter::emitStoreToEnvSized(
    uint32_t spec,
    uint32_t env,
    uint32_t slot,
    uint32_t val) {
  uint8_t s = 0;
  uint8_t rEnv = shortIn(env, s);
  uint8_t rVal = shortIn(val, s);
  assert(!(spec & kExtOpSpec) && "must be in the first level");
  recordDebugLoc(/* canThrow */ false);
  uint8_t buf[16];
  buf[0] = static_cast<uint8_t>(spec);
  buf[1] = rEnv;
  size_t len = 2 +
      RawBCGen::putSizedUInt(
                   buf + 2, slot, static_cast<uint8_t>((spec >> 20) & 0xF));
  buf[len++] = rVal;
  bcGen_.appendBytes(buf, len);
}

void DirectFuncEmitter::emitCreateTopLevelEnvironment(
    uint32_t dst,
    uint32_t size) {
  if (size > static_cast<uint32_t>(UINT16_MAX) + 1) {
    encodingOverflow_ = true;
    return;
  }
  emitOut1Imm(packOpSpec(CreateTopLevelEnvironmentOp, kDbgNone, 4), dst, size);
}

void DirectFuncEmitter::emitCreateEnvironment(
    uint32_t dst,
    uint32_t parentEnv,
    uint32_t size) {
  if (size > static_cast<uint32_t>(UINT16_MAX) + 1) {
    encodingOverflow_ = true;
    return;
  }
  emitOut1In1Imm(
      packOpSpec(CreateEnvironmentOp, kDbgNone, 4), dst, parentEnv, size);
}

void DirectFuncEmitter::emitThrow(uint32_t src) {
  emitIn1(packOpSpec(ThrowOp, kDbgThrowForce), src);
  lastTerminatedPC_ = getCurrentLocation();
}

void DirectFuncEmitter::emitThrowErrorBuiltin(
    BuiltinMethod::Enum builtin,
    llvh::StringRef msg) {
  uint32_t msgReg = allocTemp();
  uint32_t msgID = modCtx_.getOrAddStringID(msg);
  emitLoadConstStringByID(msgReg, msgID);
  uint32_t tmpDst = allocTemp();
  emitBuiltinCall(tmpDst, builtin, {msgReg});
  freeTemp(tmpDst);
  freeTemp(msgReg);
}

void DirectFuncEmitter::emitCreateBaseClass(
    uint32_t clsOut,
    uint32_t homeObjOut,
    uint32_t envReg,
    uint32_t funcID) {
  uint8_t s = 0;
  PendingSpill spCls, spHome;
  uint8_t rCls = shortOut(clsOut, s, spCls);
  uint8_t rHome = shortOut(homeObjOut, s, spHome);
  uint8_t rEnv = shortIn(envReg, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitCreateBaseClass(rCls, rHome, rEnv, funcID);
  flushSpill(spHome);
  flushSpill(spCls);
}

void DirectFuncEmitter::emitCreateDerivedClass(
    uint32_t clsOut,
    uint32_t homeObjOut,
    uint32_t envReg,
    uint32_t superClsReg,
    uint32_t funcID) {
  uint8_t s = 0;
  PendingSpill spCls, spHome;
  uint8_t rCls = shortOut(clsOut, s, spCls);
  uint8_t rHome = shortOut(homeObjOut, s, spHome);
  uint8_t rEnv = shortIn(envReg, s);
  uint8_t rSuper = shortIn(superClsReg, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitCreateDerivedClass(rCls, rHome, rEnv, rSuper, funcID);
  flushSpill(spHome);
  flushSpill(spCls);
}

void DirectFuncEmitter::emitGetOwnPrivateBySym(
    uint32_t dst,
    uint32_t obj,
    uint32_t sym) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rObj = shortIn(obj, s);
  uint8_t rSym = shortIn(sym, s);
  uint8_t cacheIdx = acquirePrivateNameCacheIdx();
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitGetOwnPrivateBySym(rDst, rObj, cacheIdx, rSym);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitPutOwnPrivateBySym(
    uint32_t obj,
    uint32_t val,
    uint32_t sym) {
  uint8_t s = 0;
  uint8_t rObj = shortIn(obj, s);
  uint8_t rVal = shortIn(val, s);
  uint8_t rSym = shortIn(sym, s);
  uint8_t cacheIdx = acquirePrivateNameCacheIdx();
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitPutOwnPrivateBySym(rObj, rVal, cacheIdx, rSym);
}

void DirectFuncEmitter::emitGetByIdWithReceiverLong(
    uint32_t dst,
    uint32_t obj,
    uint32_t receiver,
    uint32_t strID) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rObj = shortIn(obj, s);
  uint8_t rRecv = shortIn(receiver, s);
  uint8_t cacheIdx = acquireReadCacheIdx();
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitGetByIdWithReceiverLong(rDst, rObj, cacheIdx, rRecv, strID);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitCreateThisForSuper(
    uint32_t dst,
    uint32_t closure,
    uint32_t newTarget) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rClosure = shortIn(closure, s);
  uint8_t rNT = shortIn(newTarget, s);
  uint8_t cacheIdx = acquireReadCacheIdx();
  uint16_t shapeIdx = static_cast<uint16_t>(modCtx_.bm.addEmptyObjectShape());
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitCreateThisForSuper(rDst, rClosure, rNT, cacheIdx, shapeIdx);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitCallWithNewTarget(
    uint32_t dst,
    uint32_t callee,
    uint32_t newTarget,
    uint32_t argCount) {
  if (argCount > maxCallArgs_) {
    maxCallArgs_ = argCount;
  }
  if (argCount <= UINT8_MAX) {
    emitOut1In2Imm(
        packOpSpec(CallWithNewTargetOp, kDbgThrowForce, 1),
        dst,
        callee,
        newTarget,
        static_cast<uint8_t>(argCount));
    return;
  }
  uint32_t argCountReg = allocTemp();
  emitLoadConstNumber(argCountReg, static_cast<double>(argCount));
  emitCallWithNewTargetLong(dst, callee, newTarget, argCountReg);
  freeTemp(argCountReg);
}

void DirectFuncEmitter::emitRet(uint32_t src) {
  emitIn1(packOpSpec(RetOp, kDbgForce), src);
  lastTerminatedPC_ = getCurrentLocation();
}

void DirectFuncEmitter::emitDefineOwnByVal(
    uint32_t obj,
    uint32_t val,
    uint32_t prop,
    uint8_t en) {
  uint8_t s = 0;
  uint8_t rObj = shortIn(obj, s);
  uint8_t rVal = shortIn(val, s);
  uint8_t rProp = shortIn(prop, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitDefineOwnByVal(rObj, rVal, rProp, en);
}

void DirectFuncEmitter::emitCall3(
    uint32_t dst,
    uint32_t callee,
    uint32_t a0,
    uint32_t a1,
    uint32_t a2) {
  uint8_t s = 0;
  PendingSpill spDst;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rCallee = shortIn(callee, s);
  uint8_t rA0 = shortIn(a0, s);
  uint8_t rA1 = shortIn(a1, s);
  uint8_t rA2 = shortIn(a2, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitCall3(rDst, rCallee, rA0, rA1, rA2);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitCall4(
    uint32_t dst,
    uint32_t callee,
    uint32_t a0,
    uint32_t a1,
    uint32_t a2,
    uint32_t a3) {
  assert(!wideMode_ && "Call4 must be downgraded to Call in wide mode");
  markRegWritten(dst);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitCall4(dst, callee, a0, a1, a2, a3);
}

void DirectFuncEmitter::emitGetPNameList(
    uint32_t iter,
    uint32_t base,
    uint32_t idx,
    uint32_t size) {
  // GetPNameList(iter: Out, base: InOut, idx: InOut, size: InOut).
  // Write-backs in VM order: base, idx, size, then primary O1REG (iter) LAST.
  uint8_t s = 0;
  PendingSpill spIter, spBase, spIdx, spSize;
  uint8_t rIter = shortOut(iter, s, spIter);
  uint8_t rBase = shortInOut(base, s, spBase);
  uint8_t rIdx = shortInOut(idx, s, spIdx);
  uint8_t rSize = shortInOut(size, s, spSize);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitGetPNameList(rIter, rBase, rIdx, rSize);
  flushSpill(spBase);
  flushSpill(spIdx);
  flushSpill(spSize);
  flushSpill(spIter);
}

void DirectFuncEmitter::emitGetNextPName(
    uint32_t prop,
    uint32_t iter,
    uint32_t base,
    uint32_t idx,
    uint32_t size) {
  // GetNextPName(prop: Out, iter: In, base: In, idx: InOut, size: In).
  // Write-backs in VM order: idx, then primary O1REG (prop) LAST. Max 5 regs.
  uint8_t s = 0;
  PendingSpill spProp, spIdx;
  uint8_t rProp = shortOut(prop, s, spProp);
  uint8_t rIter = shortIn(iter, s);
  uint8_t rBase = shortIn(base, s);
  uint8_t rIdx = shortInOut(idx, s, spIdx);
  uint8_t rSize = shortIn(size, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitGetNextPName(rProp, rIter, rBase, rIdx, rSize);
  flushSpill(spIdx);
  flushSpill(spProp);
}

void DirectFuncEmitter::emitIteratorBegin(uint32_t iter, uint32_t srcOrNext) {
  // IteratorBegin(iter: Out [write-only, NO reload!], srcOrNext: InOut).
  // Write-backs in VM order: srcOrNext, then primary O1REG (iter) LAST.
  uint8_t s = 0;
  PendingSpill spIter, spSrc;
  uint8_t rIter = shortOut(iter, s, spIter);
  uint8_t rSrc = shortInOut(srcOrNext, s, spSrc);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitIteratorBegin(rIter, rSrc);
  flushSpill(spSrc);
  flushSpill(spIter);
}

void DirectFuncEmitter::emitIteratorNext(
    uint32_t dst,
    uint32_t iter,
    uint32_t srcOrNext) {
  // IteratorNext(dst: Out, iter: InOut, srcOrNext: In).
  // Write-backs in VM order: iter, then primary O1REG (dst) LAST.
  uint8_t s = 0;
  PendingSpill spDst, spIter;
  uint8_t rDst = shortOut(dst, s, spDst);
  uint8_t rIter = shortInOut(iter, s, spIter);
  uint8_t rSrc = shortIn(srcOrNext, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitIteratorNext(rDst, rIter, rSrc);
  flushSpill(spIter);
  flushSpill(spDst);
}

void DirectFuncEmitter::emitIteratorClose(
    uint32_t iter,
    uint32_t srcOrNext,
    uint8_t ignoreInner) {
  uint8_t s = 0;
  uint8_t rIter = shortIn(iter, s);
  uint8_t rSrc = shortIn(srcOrNext, s);
  recordDebugLoc(/* canThrow */ true, /* forceValid */ true);
  bcGen_.emitIteratorClose(rIter, rSrc, ignoreInner);
}

offset_t DirectFuncEmitter::emitUIntSwitchImm(
    uint32_t discr,
    uint32_t tableOff,
    int32_t defaultOff,
    uint32_t minVal,
    uint32_t maxVal) {
  uint8_t s = 0;
  uint8_t rDiscr = shortIn(discr, s);
  recordDebugLoc(/* canThrow */ false);
  return bcGen_.emitUIntSwitchImm(rDiscr, tableOff, defaultOff, minVal, maxVal);
}

offset_t DirectFuncEmitter::emitStringSwitchImm(
    uint32_t discr,
    uint32_t swIdx,
    uint32_t tableOff,
    int32_t defaultOff,
    uint32_t tableSize) {
  uint8_t s = 0;
  uint8_t rDiscr = shortIn(discr, s);
  recordDebugLoc(/* canThrow */ false);
  return bcGen_.emitStringSwitchImm(
      rDiscr, swIdx, tableOff, defaultOff, tableSize);
}

void DirectFuncEmitter::patchAddr32(uint32_t instLoc, uint32_t targetOff) {
  int32_t rel = static_cast<int32_t>(targetOff) - static_cast<int32_t>(instLoc);
  patchUInt32(instLoc + 1, static_cast<uint32_t>(rel));
}

void DirectFuncEmitter::enterTry(
    SurroundingTry &tryObj,
    std::function<void(ControlFlowChange, DirectLabel *)> genFinalizer) {
  tryObj.outer = surroundingTry_;
  tryObj.depth = surroundingTry_ ? surroundingTry_->depth + 1 : 0;
  tryObj.savedLexScope = curLexScope_;
  tryObj.savedDirectScopeID = curDirectScopeID_;
  tryObj.savedEnvReg = curEnvReg_;
  tryObj.savedEnvDepth = curEnvDepth_;
  tryObj.savedEnvStackSize = envStack_.size();
  tryObj.curRangeStart = getCurrentLocation();
  tryObj.rangeOpen = true;
  tryObj.genFinalizer = std::move(genFinalizer);
  tryObj.catchTdzState = curTdzState_;
  tryObj.hasCatchTdzEntry = true;
  if (isGeneratorInner() && !tryObj.finBodyLabel && tryObj.outer != nullptr) {
    // Catch-only try/catch inside GeneratorInner inherits the nearest enclosing
    // cleanup and return target (never overwriting caller-initialized
    // genOuterTry_.genReturnTarget when outer == nullptr).
    tryObj.nearestCleanup = tryObj.outer->nearestCleanup;
    tryObj.parentCleanup = tryObj.nearestCleanup;
    tryObj.cleanupDepth =
        tryObj.nearestCleanup ? tryObj.nearestCleanup->cleanupDepth : 0;
    tryObj.genReturnTarget = tryObj.outer->genReturnTarget;
  }
  surroundingTry_ = &tryObj;
}

void DirectFuncEmitter::leaveTry(SurroundingTry &tryObj) {
  assert(surroundingTry_ == &tryObj && "mismatched SurroundingTry leave");
  uint32_t curLoc = getCurrentLocation();
  if (tryObj.rangeOpen && curLoc > tryObj.curRangeStart) {
    tryObj.ranges.push_back({tryObj.curRangeStart, curLoc});
  }
  tryObj.rangeOpen = false;
  recordTdzAtPossibleThrow();
  surroundingTry_ = tryObj.outer;
  curLexScope_ = tryObj.savedLexScope;
  curDirectScopeID_ = tryObj.savedDirectScopeID;
  curEnvReg_ = tryObj.savedEnvReg;
  curEnvDepth_ = tryObj.savedEnvDepth;
  envStack_.resize(tryObj.savedEnvStackSize);
  recordScopeTransitionDebugLoc();
}

void DirectFuncEmitter::finalizeTryHandlers(const SurroundingTry &tryObj) {
  assert(
      tryObj.catchLabel.offset != DirectLabel::kUnbound &&
      "catchLabel must be bound before finalizeTryHandlers");
  for (const auto &[start, end] : tryObj.ranges) {
    if (start < end) {
      rawExceptionHandlers_.push_back(
          DirectExceptionHandler{
              start,
              end,
              tryObj.catchLabel.offset,
              tryObj.depth,
              static_cast<uint32_t>(rawExceptionHandlers_.size())});
    }
  }
}

void DirectFuncEmitter::emitUnwindAndTransfer(
    SurroundingTry *targetTry,
    ControlFlowChange cfc,
    DirectLabel *continueTarget,
    llvh::function_ref<void()> emitTransfer) {
  SurroundingTry *sourceTry = surroundingTry_;
  if (sourceTry == targetTry) {
    emitTransfer();
    blockTerminated_ = true;
    return;
  }

  llvh::SmallVector<SurroundingTry *, 4> exited;
  for (SurroundingTry *t = sourceTry; t != targetTry; t = t->outer) {
    assert(t && "invalid SurroundingTry chain");
    exited.push_back(t);
  }

  // Save emitter state so reachable code emitted after this transfer (e.g.
  // after `if (cond) return 1;`) sees the original enclosing scope and tries.
  sema::LexicalScope *savedLexScope = curLexScope_;
  DirectScopeID savedDirectScopeID = curDirectScopeID_;
  uint32_t savedEnvReg = curEnvReg_;
  uint32_t savedEnvDepth = curEnvDepth_;
  llvh::SmallVector<ActiveEnvFrame, 4> savedEnvStack = envStack_;
  TdzStateMap savedTdzState = curTdzState_;

  // Sequentially close ONLY try_i right before running try_i->genFinalizer so
  // try_{i+1}..try_k remain open to catch any exception thrown inside finally.
  // Once a finalizer terminates (e.g. abrupt return/break/throw), stop running
  // further outer finalizers and emitTransfer() while still closing any
  // remaining open try ranges before restoring surroundingTry_.
  bool finalizerTerminated = false;
  for (SurroundingTry *tryI : exited) {
    uint32_t curLoc = getCurrentLocation();
    if (tryI->rangeOpen && curLoc > tryI->curRangeStart) {
      tryI->ranges.push_back({tryI->curRangeStart, curLoc});
    }
    tryI->rangeOpen = false;

    if (finalizerTerminated)
      continue;

    surroundingTry_ = tryI->outer;
    curLexScope_ = tryI->savedLexScope;
    curDirectScopeID_ = tryI->savedDirectScopeID;
    curEnvReg_ = tryI->savedEnvReg;
    curEnvDepth_ = tryI->savedEnvDepth;
    envStack_.resize(tryI->savedEnvStackSize);
    recordScopeTransitionDebugLoc();

    if (tryI->genFinalizer) {
      blockTerminated_ = false;
      tryI->genFinalizer(cfc, continueTarget);
      if (blockTerminated_) {
        finalizerTerminated = true;
      }
    }
  }

  if (!finalizerTerminated) {
    emitTransfer();
  }

  // Restore emitter state and reopen EVERY exited try at the new PC.
  surroundingTry_ = sourceTry;
  curLexScope_ = savedLexScope;
  curDirectScopeID_ = savedDirectScopeID;
  curEnvReg_ = savedEnvReg;
  curEnvDepth_ = savedEnvDepth;
  envStack_ = std::move(savedEnvStack);
  curTdzState_ = std::move(savedTdzState);
  recordScopeTransitionDebugLoc();

  uint32_t reopenLoc = getCurrentLocation();
  for (SurroundingTry *tryI : exited) {
    tryI->curRangeStart = reopenLoc;
    tryI->rangeOpen = true;
  }
  blockTerminated_ = true;
}

void DirectFuncEmitter::emitOptionalInit(
    uint32_t valReg,
    ESTree::Node *init,
    Identifier nameHint) {
  if (!init)
    return;
  DirectLabel getDefault;
  DirectLabel doneDefault;
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, getDefault, valReg);
  emitJmpTo(doneDefault);

  TdzStateMap preDefaultTdz = curTdzState_;
  bindLabel(getDefault);
  ExprVal defVal = genExpr(init, valReg, nameHint);
  if (defVal.kind != ExprVal::Kind::Reg || defVal.reg != valReg) {
    emitMaterializeInto(defVal, valReg);
    releaseVal(defVal);
  }
  joinTdzState(curTdzState_, preDefaultTdz);
  bindLabel(doneDefault);
}

void DirectFuncEmitter::emitGuardedIteratorClose(
    uint32_t iterReg,
    uint32_t srcOrNextReg,
    bool ignoreInnerException) {
  DirectLabel skipClose;
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, skipClose, iterReg);
  emitIteratorClose(iterReg, srcOrNextReg, ignoreInnerException ? 1 : 0);
  bindLabel(skipClose);
}

// === Constant folding & AST helpers ===

bool DirectFuncEmitter::tryEvalConstExpr(ESTree::Node *node, ExprVal &out) {
  if (!node)
    return false;

  switch (node->getKind()) {
    case ESTree::NodeKind::NullLiteral:
      out = ExprVal::makeNull();
      return true;
    case ESTree::NodeKind::BooleanLiteral:
      out = ExprVal::makeBool(
          llvh::cast<ESTree::BooleanLiteralNode>(node)->_value);
      return true;
    case ESTree::NodeKind::NumericLiteral:
      out = ExprVal::makeNumber(
          llvh::cast<ESTree::NumericLiteralNode>(node)->_value);
      return true;
    case ESTree::NodeKind::StringLiteral:
      out = ExprVal::makeString(
          llvh::cast<ESTree::StringLiteralNode>(node)->_value);
      return true;
    case ESTree::NodeKind::UnaryExpression: {
      auto *u = llvh::cast<ESTree::UnaryExpressionNode>(node);
      UniqueString *op = u->_operator;
      if (op->str() == "void") {
        ExprVal inner;
        if (tryEvalConstExpr(u->_argument, inner)) {
          out = ExprVal::makeUndefined();
          return true;
        }
        return false;
      }
      ExprVal arg;
      if (!tryEvalConstExpr(u->_argument, arg))
        return false;
      if (op == kw_.identBang) {
        out = ExprVal::makeBool(!isConstTruthy(arg));
        return true;
      }
      if (arg.constKind == ExprVal::ConstKind::Number) {
        if (op == kw_.identMinus) {
          out = ExprVal::makeNumber(-arg.numVal);
          return true;
        }
        if (op == kw_.identPlus) {
          out = ExprVal::makeNumber(arg.numVal);
          return true;
        }
        if (op == kw_.identTilde) {
          out = ExprVal::makeNumber(
              static_cast<double>(~truncateToInt32(arg.numVal)));
          return true;
        }
      }
      return false;
    }
    case ESTree::NodeKind::BinaryExpression: {
      auto *bin = llvh::cast<ESTree::BinaryExpressionNode>(node);
      auto isPlusMinus = [this](const ESTree::BinaryExpressionNode *b) {
        return b &&
            (b->_operator == kw_.identPlus || b->_operator == kw_.identMinus);
      };
      // Linearize left-nested `+`/`-` chains iteratively so 30,000-link chains
      // (e.g. `x + 1 + 2 + ...`) never overflow the C++ stack before
      // genBinaryExpr runs linearizeLeft.
      if (isPlusMinus(bin) &&
          isPlusMinus(
              llvh::dyn_cast_or_null<ESTree::BinaryExpressionNode>(
                  bin->_left))) {
        auto list = ESTree::linearizeLeft(bin, {"+", "-"});
        ExprVal acc;
        if (!tryEvalConstExpr(list[0]->_left, acc)) {
          return false;
        }
        for (ESTree::BinaryExpressionNode *cur : list) {
          ExprVal rhs;
          if (!tryEvalConstExpr(cur->_right, rhs)) {
            return false;
          }
          if (cur->_operator == kw_.identPlus &&
              acc.constKind == ExprVal::ConstKind::String &&
              rhs.constKind == ExprVal::ConstKind::String) {
            llvh::StringRef ls = acc.strVal->str();
            llvh::StringRef rs = rhs.strVal->str();
            if (ls.size() + rs.size() > 1024) {
              return false;
            }
            std::string concat;
            concat.reserve(ls.size() + rs.size());
            concat.append(ls.data(), ls.size());
            concat.append(rs.data(), rs.size());
            acc = ExprVal::makeString(
                context_.getIdentifier(concat).getUnderlyingPointer());
          } else if (
              acc.constKind == ExprVal::ConstKind::Number &&
              rhs.constKind == ExprVal::ConstKind::Number) {
            acc = ExprVal::makeNumber(
                cur->_operator == kw_.identPlus ? (acc.numVal + rhs.numVal)
                                                : (acc.numVal - rhs.numVal));
          } else {
            return false;
          }
        }
        out = acc;
        return true;
      }

      ExprVal lhs;
      ExprVal rhs;
      if (!tryEvalConstExpr(bin->_left, lhs) ||
          !tryEvalConstExpr(bin->_right, rhs)) {
        return false;
      }
      llvh::StringRef op = bin->_operator->str();
      if (lhs.constKind == ExprVal::ConstKind::String &&
          rhs.constKind == ExprVal::ConstKind::String && op == "+") {
        llvh::StringRef ls = lhs.strVal->str();
        llvh::StringRef rs = rhs.strVal->str();
        if (ls.size() + rs.size() <= 1024) {
          std::string concat;
          concat.reserve(ls.size() + rs.size());
          concat.append(ls.data(), ls.size());
          concat.append(rs.data(), rs.size());
          out = ExprVal::makeString(
              context_.getIdentifier(concat).getUnderlyingPointer());
          return true;
        }
        return false;
      }
      if (lhs.constKind == ExprVal::ConstKind::Number &&
          rhs.constKind == ExprVal::ConstKind::Number) {
        double a = lhs.numVal;
        double b = rhs.numVal;
        if (op == "+") {
          out = ExprVal::makeNumber(a + b);
          return true;
        }
        if (op == "-") {
          out = ExprVal::makeNumber(a - b);
          return true;
        }
        if (op == "*") {
          out = ExprVal::makeNumber(a * b);
          return true;
        }
        if (op == "/" && b != 0.0) {
          out = ExprVal::makeNumber(a / b);
          return true;
        }
        if (op == "%" && b != 0.0) {
          out = ExprVal::makeNumber(std::fmod(a, b));
          return true;
        }
        if (op == "<<") {
          uint32_t ua = static_cast<uint32_t>(truncateToInt32(a));
          uint32_t sb = truncateToUInt32(b) & 0x1fu;
          out = ExprVal::makeNumber(
              static_cast<double>(static_cast<int32_t>(ua << sb)));
          return true;
        }
        if (op == ">>") {
          int32_t ia = truncateToInt32(a);
          uint32_t sb = truncateToUInt32(b) & 0x1fu;
          out = ExprVal::makeNumber(static_cast<double>(ia >> sb));
          return true;
        }
        if (op == ">>>") {
          uint32_t ua = truncateToUInt32(a);
          uint32_t sb = truncateToUInt32(b) & 0x1fu;
          out = ExprVal::makeNumber(static_cast<double>(ua >> sb));
          return true;
        }
        if (op == "&") {
          out = ExprVal::makeNumber(
              static_cast<double>(truncateToInt32(a) & truncateToInt32(b)));
          return true;
        }
        if (op == "|") {
          out = ExprVal::makeNumber(
              static_cast<double>(truncateToInt32(a) | truncateToInt32(b)));
          return true;
        }
        if (op == "^") {
          out = ExprVal::makeNumber(
              static_cast<double>(truncateToInt32(a) ^ truncateToInt32(b)));
          return true;
        }
        if (op == "<") {
          out = ExprVal::makeBool(a < b);
          return true;
        }
        if (op == "<=") {
          out = ExprVal::makeBool(a <= b);
          return true;
        }
        if (op == ">") {
          out = ExprVal::makeBool(a > b);
          return true;
        }
        if (op == ">=") {
          out = ExprVal::makeBool(a >= b);
          return true;
        }
        if (op == "==" || op == "===") {
          out = ExprVal::makeBool(a == b);
          return true;
        }
        if (op == "!=" || op == "!==") {
          out = ExprVal::makeBool(a != b);
          return true;
        }
      }
      return false;
    }
    default:
      return false;
  }
}

bool DirectFuncEmitter::isConstTruthy(const ExprVal &val) {
  assert(val.kind == ExprVal::Kind::Const && "expected Const ExprVal");
  switch (val.constKind) {
    case ExprVal::ConstKind::Undefined:
    case ExprVal::ConstKind::Null:
      return false;
    case ExprVal::ConstKind::Bool:
      return val.boolVal;
    case ExprVal::ConstKind::Number:
      return val.numVal != 0.0 && !std::isnan(val.numVal);
    case ExprVal::ConstKind::String:
      return !val.strVal->str().empty();
  }
  llvm_unreachable("invalid ConstKind");
}

bool DirectFuncEmitter::isConstZeroNumber(ESTree::Node *node) {
  ExprVal cv;
  return tryEvalConstExpr(node, cv) &&
      cv.constKind == ExprVal::ConstKind::Number && cv.numVal == 0.0;
}

llvh::StringRef DirectFuncEmitter::propertyKeyAsString(
    llvh::SmallVectorImpl<char> &storage,
    ESTree::Node *key) {
  if (auto *lit = llvh::dyn_cast<ESTree::StringLiteralNode>(key)) {
    return lit->_value->str();
  }
  if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(key)) {
    return id->_name->str();
  }
  if (auto *num = llvh::dyn_cast<ESTree::NumericLiteralNode>(key)) {
    storage.resize(NUMBER_TO_STRING_BUF_SIZE);
    return numberToString(num->_value, storage.data(), storage.size());
  }
  if (auto *bi = llvh::dyn_cast<ESTree::BigIntLiteralNode>(key)) {
    return bi->_bigint->str();
  }
  llvm_unreachable("Unsupported non-computed property key kind");
}

bool DirectFuncEmitter::constValToLiteralElem(
    const ExprVal &val,
    bool allowUndefined,
    DirectLiteralElem &out) {
  if (val.kind != ExprVal::Kind::Const)
    return false;
  switch (val.constKind) {
    case ExprVal::ConstKind::Undefined:
      if (!allowUndefined)
        return false;
      out = DirectLiteralElem::makeUndefined();
      return true;
    case ExprVal::ConstKind::Null:
      out = DirectLiteralElem::makeNull();
      return true;
    case ExprVal::ConstKind::Bool:
      out = val.boolVal ? DirectLiteralElem::makeTrue()
                        : DirectLiteralElem::makeFalse();
      return true;
    case ExprVal::ConstKind::Number: {
      double d = val.numVal;
      if (!(d == 0.0 && std::signbit(d)) &&
          d >= static_cast<double>(std::numeric_limits<int32_t>::min()) &&
          d <= static_cast<double>(std::numeric_limits<int32_t>::max())) {
        int32_t iv = static_cast<int32_t>(d);
        if (static_cast<double>(iv) == d) {
          out = DirectLiteralElem::makeInteger(iv);
          return true;
        }
      }
      out = DirectLiteralElem::makeNumber(d);
      return true;
    }
    case ExprVal::ConstKind::String:
      out = DirectLiteralElem::makeString(modCtx_.getOrAddStringID(val.strVal));
      return true;
  }
  return false;
}

} // namespace hbc
} // namespace hermes
