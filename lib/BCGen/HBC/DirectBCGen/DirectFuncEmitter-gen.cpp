/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "DirectFuncEmitter.h"

#include "hermes/AST/ESTree.h"
#include "hermes/BCGen/GeneratorResumeMethod.h"
#include "hermes/FrontEndDefs/Builtins.h"

namespace hermes {
namespace hbc {

namespace {
/// Generator runtime state stored in `genEnv[layout.stateSlot]`.
constexpr uint8_t kGenStateSuspendedStart = 0;
constexpr uint8_t kGenStateSuspendedYield = 1;
constexpr uint8_t kGenStateExecuting = 2;
constexpr uint8_t kGenStateCompleted = 3;

/// Remove the last occurrence of \p reg from \p vec, returning true if removed.
bool eraseLastReg(llvh::SmallVectorImpl<uint32_t> &vec, uint32_t reg) {
  for (size_t i = vec.size(); i > 0; --i) {
    if (vec[i - 1] == reg) {
      vec.erase(vec.begin() + (i - 1));
      return true;
    }
  }
  return false;
}
} // namespace

Identifier DirectFuncEmitter::makeDirectAnonName(llvh::StringRef base) {
  llvh::SmallString<64> buf("?anon_0_");
  buf.append(base);
  return context_.getIdentifier(buf);
}

void DirectFuncEmitter::pushLiveTempReg(uint32_t reg) {
  gen_->liveTempRegs.push_back(reg);
}

void DirectFuncEmitter::popLiveTempReg(uint32_t reg) {
  eraseLastReg(gen_->liveTempRegs, reg);
}

void DirectFuncEmitter::pushActiveFixedReg(uint32_t reg) {
  gen_->activeFixedRegs.push_back(reg);
}

void DirectFuncEmitter::popActiveFixedReg(uint32_t reg) {
  eraseLastReg(gen_->activeFixedRegs, reg);
}

bool DirectFuncEmitter::excludeRegFromSpill(uint32_t reg) {
  return eraseLastReg(gen_->liveTempRegs, reg);
}

void DirectFuncEmitter::restoreRegToSpill(uint32_t reg) {
  gen_->liveTempRegs.push_back(reg);
}

void DirectFuncEmitter::resetGenState() {
  if (!gen_) {
    gen_ = std::make_unique<GenState>();
  } else {
    gen_->iterResultShapes[0] = IterResultShapeCache{};
    gen_->iterResultShapes[1] = IterResultShapeCache{};
    gen_->liveTempRegs.clear();
    gen_->activeFixedRegs.clear();
    gen_->genResumeLabels.clear();
    gen_->transferTargets.clear();
    gen_->genTransferDispatchLabel = nullptr;
    gen_->cleanupCursor = 0;
    gen_->cleanupSlotMap.clear();
  }
}

void DirectFuncEmitter::resolveGenTransferLabel(uint32_t idx) {
  const GotoLabel &gl = labels_[idx];
  auto findTarget = [&](uint64_t key) -> TransferTargetEntry * {
    for (TransferTargetEntry &e : gen_->transferTargets) {
      if (e.key == key)
        return &e;
    }
    return nullptr;
  };
  if (gl.breakTarget) {
    if (TransferTargetEntry *te = findTarget(packTransferKey(idx, false))) {
      assert(
          gl.breakTarget->offset != DirectLabel::kUnbound &&
          "breakTarget must be bound before ~ScopedLabel()");
      te->resolvedOffset = gl.breakTarget->offset;
    }
  }
  if (gl.continueTarget) {
    if (TransferTargetEntry *te = findTarget(packTransferKey(idx, true))) {
      assert(
          gl.continueTarget->offset != DirectLabel::kUnbound &&
          "continueTarget must be bound before ~ScopedLabel()");
      if (emitAsyncBreakCheck_) {
        // Emit a destination-side trampoline executing AsyncBreakCheck once
        // before jumping to continueTarget so routed backward continues
        // through L_transferDispatch remain interruptible with continueTarget's
        // bound debug scope.
        DirectLabel skipTramp;
        const bool needSkip = !blockTerminated_;
        if (needSkip) {
          emitJmpTo(skipTramp);
        }
        DirectLabel trampLabel;
        sema::LexicalScope *savedLexScope = curLexScope_;
        DirectScopeID savedDirectScopeID = curDirectScopeID_;
        uint32_t savedEnvReg = curEnvReg_;
        uint32_t savedStmt = statementCount_;
        if (gl.continueTarget->boundEnvReg != kInvalidReg &&
            gl.continueTarget->boundLexScope != nullptr) {
          curLexScope_ = gl.continueTarget->boundLexScope;
          curDirectScopeID_ = gl.continueTarget->boundDirectScopeID;
          curEnvReg_ = gl.continueTarget->boundEnvReg;
        }
        statementCount_ = 0;
        bindLabel(trampLabel);
        emitJmpTo(*gl.continueTarget);
        curLexScope_ = savedLexScope;
        curDirectScopeID_ = savedDirectScopeID;
        curEnvReg_ = savedEnvReg;
        statementCount_ = savedStmt;
        te->resolvedOffset = trampLabel.offset;
        if (needSkip) {
          bindLabel(skipTramp);
        }
      } else {
        te->resolvedOffset = gl.continueTarget->offset;
      }
    }
  }
}

void DirectFuncEmitter::swapPrepassState(DirectFuncEmitter &other) {
  scopeOwner_.swap(other.scopeOwner_);
  classMetaMap_.swap(other.classMetaMap_);
  loopPreOrder_.swap(other.loopPreOrder_);
  loopOwnedScopes_.swap(other.loopOwnedScopes_);
  loopEnvInfo_.swap(other.loopEnvInfo_);
  envDeclStorage_.swap(other.envDeclStorage_);
  objHomeObjectSlots_.swap(other.objHomeObjectSlots_);
}

void DirectFuncEmitter::emitJmpOnConstNum(
    bool equal,
    DirectLabel &target,
    uint32_t reg,
    double num) {
  bool cTemp = false;
  uint32_t cReg = getConstReg(ExprVal::makeNumber(num), cTemp);
  if (equal) {
    emitJStrictEqualTo(target, reg, cReg);
  } else {
    emitJStrictNotEqualTo(target, reg, cReg);
  }
  if (cTemp)
    freeTemp(cReg);
}

void DirectFuncEmitter::emitStoreConstNumToGenEnv(uint32_t slot, double num) {
  bool cTemp = false;
  uint32_t cReg = getConstReg(ExprVal::makeNumber(num), cTemp);
  emitStoreToEnv(rootEnvReg_, slot, cReg);
  if (cTemp)
    freeTemp(cReg);
}

void DirectFuncEmitter::emitStoreUndefToGenEnv(uint32_t slot) {
  bool uTemp = false;
  uint32_t uReg = getConstReg(ExprVal::makeUndefined(), uTemp);
  emitStoreToEnv(rootEnvReg_, slot, uReg);
  if (uTemp)
    freeTemp(uReg);
}

void DirectFuncEmitter::emitColdThrow(uint32_t reg) {
  ScopedSyntheticExplicitDebug explicitThrow(*this);
  emitThrow(reg);
}

void DirectFuncEmitter::emitColdAsyncBreakCheck() {
  if (emitAsyncBreakCheck_) {
    ScopedSyntheticExplicitDebug explicitBreak(*this);
    emitAsyncBreakCheck();
  }
}

void DirectFuncEmitter::enterForInOfIterEnv(
    const LoopEnvInfo *envDesc,
    sema::LexicalScope *loopScope,
    bool emitDecls) {
  if (envDesc) {
    emitCreateInnerLoopEnv(envDesc->envReg, envDesc->iterEnvSize);
    if (loopScope) {
      curLexScope_ = loopScope;
    }
    pushActiveEnv(envDesc->iterEnvDepth, envDesc->envReg, envDesc->iterScopeID);
  }
  if (emitDecls && loopScope) {
    emitScopeDeclarations(loopScope);
  }
}

void DirectFuncEmitter::leaveForInOfIterEnv(
    const LoopEnvInfo *envDesc,
    sema::LexicalScope *prevScope) {
  if (envDesc) {
    curLexScope_ = prevScope;
    popActiveEnv();
  }
}

void DirectFuncEmitter::emitForInOfLhsStore(
    ESTree::Node *left,
    uint32_t valReg) {
  if (auto *vd = llvh::dyn_cast<ESTree::VariableDeclarationNode>(left)) {
    auto *declarator =
        llvh::cast<ESTree::VariableDeclaratorNode>(&vd->_declarations.front());
    emitDestructuringStore(declarator->_id, valReg, /* isDeclInit */ true);
  } else {
    emitDestructuringStore(left, valReg, /* isDeclInit */ false);
  }
}

void DirectFuncEmitter::emitGetMethod(
    uint32_t dstReg,
    uint32_t objReg,
    llvh::StringRef propName) {
  UniqueString *nameStr =
      context_.getIdentifier(propName).getUnderlyingPointer();
  emitBuiltinCallVals(
      dstReg,
      BuiltinMethod::HermesBuiltin_getMethod,
      {ExprVal::makeReg(objReg, /* isTemp */ false),
       ExprVal::makeString(nameStr)});
}

void DirectFuncEmitter::emitCallBuiltin1(
    uint32_t dstReg,
    BuiltinMethod::Enum builtin,
    uint32_t argReg) {
  uint32_t fnReg = allocTemp();
  emitGetBuiltinClosure(fnReg, builtin);
  bool undefTemp = false;
  uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefTemp);
  emitCallSequenceVals(
      dstReg, fnReg, undefReg, {ExprVal::makeReg(argReg, /* isTemp */ false)});
  if (undefTemp)
    freeTemp(undefReg);
  freeTemp(fnReg);
}

void DirectFuncEmitter::emitJumpIfPropTrue(
    uint32_t objReg,
    uint32_t propId,
    DirectLabel &target) {
  uint32_t tmp = allocTemp();
  emitPropGetById(tmp, objReg, propId, /* tryGet */ false);
  emitCondJmp1(JmpTrueOp, JmpTrueLongOp, target, tmp);
  freeTemp(tmp);
}

bool DirectFuncEmitter::buildGeneratorLayout(GeneratorLayout &outLayout) {
  assert(isAnyGeneratorOuter() && "buildGeneratorLayout requires outer role");

  // Run the shared scope/loop/class pre-pass ONCE with generator env-forcing
  // active (all user decls -> EnvSlot, ForBodyEnv outer header env materialized
  // when allocatable decls exist, root ScopeEntry created with $this/$arguments
  // slots for non-arrow functions).
  if (!prepassEnvScopes())
    return false;

  assert(
      materializeRoot_ && rootDirectScopeID_ != kInvalidDirectScopeID &&
      "generator root environment must be materialized");

  outLayout.genScopeID = rootDirectScopeID_;
  outLayout.genEnvDepth = incomingEnvDepth_ + 1;

  // Static initial body TDZ state for sync GeneratorOuter -> GeneratorInner
  // handoff (keyed by packPhysicalBindingID).
  if (enableTDZ_) {
    llvh::DenseMap<const sema::Decl *, DeclStorage> storageMap;
    storageMap.reserve(envDeclStorage_.size());
    for (const auto &[decl, st] : envDeclStorage_) {
      storageMap[decl] = st;
    }
    if (sema::LexicalScope *paramScope = semInfo_->getParameterScope()) {
      for (const sema::Decl *decl : paramScope->decls) {
        auto it = storageMap.find(decl);
        if (it == storageMap.end())
          continue;
        if (decl->kind == sema::Decl::Kind::Parameter) {
          outLayout.initialBodyTdz[packPhysicalBindingID(it->second)] =
              TdzState::DefInit;
        }
      }
    }
    if (sema::LexicalScope *bodyScope = semInfo_->getFunctionBodyScope()) {
      for (const sema::Decl *decl : bodyScope->decls) {
        auto it = storageMap.find(decl);
        if (it == storageMap.end())
          continue;
        if (decl->kind == sema::Decl::Kind::Parameter ||
            decl->kind == sema::Decl::Kind::Var) {
          outLayout.initialBodyTdz[packPhysicalBindingID(it->second)] =
              TdzState::DefInit;
        } else if (declObeysTDZ(decl)) {
          outLayout.initialBodyTdz[packPhysicalBindingID(it->second)] =
              TdzState::Uninit;
        }
      }
    }
  }

  // Single AST pre-pass over inner's executable AST to detect suspension points
  // and allocate private `(finKind, finVal)` slot pairs for cleanup constructs.
  DirectScopeTable::ScopeEntry &entry =
      modCtx_.scopeTable.scopes[outLayout.genScopeID - 1];

  auto allocGenSlot = [&entry]() -> uint32_t {
    uint32_t slot = static_cast<uint32_t>(entry.slotDecls.size());
    entry.slotDecls.push_back(nullptr);
    return slot;
  };

  outLayout.stateSlot = allocGenSlot();
  outLayout.resumeIdxSlot = allocGenSlot();
  outLayout.handoffValSlot = allocGenSlot();

  // For AsyncOuter, allocate raw incoming parameter slots (`$rawParam[0..K-1]`,
  // skipping Flow `this`) and optional `$rawRest` so AsyncOuter captures raw
  // args synchronously without throwing and GeneratorInner runs defaults/destr
  // inside spawnAsync's rejection boundary.
  if (isAsyncOuter()) {
    ESTree::NodeList &params = ESTree::getParams(funcNode_);
    bool firstParam = true;
    for (ESTree::Node &param : params) {
      if (firstParam) {
        firstParam = false;
        if (auto *id = llvh::dyn_cast<ESTree::IdentifierNode>(&param);
            id && id->_name == kw_.identThis) {
          continue;
        }
      }
      if (llvh::isa<ESTree::RestElementNode>(&param)) {
        outLayout.rawRestSlot = allocGenSlot();
        break;
      }
      outLayout.rawParamSlots.push_back(allocGenSlot());
    }
  }

  static constexpr DirectNodeKindMask kGenPrepassMask{
      ESTree::NodeKind::YieldExpression,
      ESTree::NodeKind::AwaitExpression,
      ESTree::NodeKind::TryStatement,
      ESTree::NodeKind::ForOfStatement,
      ESTree::NodeKind::ArrayPattern,
  };

  auto addCleanupSlots = [&](const ESTree::Node *node) {
    CleanupSlotPair pair{};
    pair.finKindSlot = allocGenSlot();
    pair.finValSlot = allocGenSlot();
    outLayout.cleanupSlots.emplace_back(node, pair);
  };

  bool prepassFailed = false;
  auto onDepthExceeded = [&](ESTree::Node *n) {
    if (!prepassFailed) {
      prepassFailed = true;
      reportPrepassDepthError(n);
    }
  };

  auto walkInnerAst = [&](ESTree::Node *root) {
    if (!root || prepassFailed)
      return;
    // walkDirectExecutableAST stops at nested FunctionLikeNode, StaticBlock,
    // ClassPrivateProperty, and walks only computed keys of ClassProperty and
    // MethodDefinition (matching the exact AST executed in GeneratorInner).
    walkDirectExecutableAST(
        root,
        kGenPrepassMask,
        [&](ESTree::Node *node) -> bool {
          switch (node->getKind()) {
            case ESTree::NodeKind::YieldExpression:
            case ESTree::NodeKind::AwaitExpression:
              outLayout.hasSuspensions = true;
              return true;
            case ESTree::NodeKind::ForOfStatement: {
              auto *fo = llvh::cast<ESTree::ForOfStatementNode>(node);
              if (fo->_await) {
                outLayout.hasSuspensions = true;
              }
              addCleanupSlots(node);
              return true;
            }
            case ESTree::NodeKind::TryStatement: {
              auto *ts = llvh::cast<ESTree::TryStatementNode>(node);
              if (ts->_finalizer) {
                addCleanupSlots(node);
              }
              return true;
            }
            case ESTree::NodeKind::ArrayPattern:
              addCleanupSlots(node);
              return true;
            default:
              return true;
          }
        },
        /* onLeave */ {},
        onDepthExceeded,
        &prepassFailed);
  };

  // Walk ONLY the AST executed inside GeneratorInner:
  // - AsyncOuter executes formal parameters inside GeneratorInner, so walk both
  //   params and body.
  // - Sync GeneratorOuter executes formal parameters synchronously in outer, so
  //   walk ONLY the body.
  if (isAsyncOuter()) {
    for (ESTree::Node &param : ESTree::getParams(funcNode_)) {
      walkInnerAst(&param);
    }
  }
  if (auto *body = ESTree::getBlockStatement(funcNode_)) {
    walkInnerAst(body);
  } else if (
      auto *af =
          llvh::dyn_cast<ESTree::ArrowFunctionExpressionNode>(funcNode_)) {
    walkInnerAst(af->_body);
  }

  if (prepassFailed)
    return false;

  // Validate every pre-passed loop environment size against the 65,536-slot HBC
  // limit before emitting inner bytecode so an oversized loop env reports a
  // clean diagnostic instead of leaving an unwritten envReg.
  for (const auto &kv : loopEnvInfo_) {
    if (kv.second.iterEnvSize > 65536 || kv.second.outerEnvSize > 65536) {
      context_.getSourceErrorManager().error(
          getFuncSourceRange().Start, "Error encoding bytecode");
      return false;
    }
  }

  const uint64_t fixedSlots = entry.slotDecls.size();
  if (fixedSlots > 65536) {
    context_.getSourceErrorManager().error(
        getFuncSourceRange().Start, "Error encoding bytecode");
    return false;
  }

  outLayout.spillBaseSlot = static_cast<uint32_t>(fixedSlots);
  outLayout.fixedEnvSize = static_cast<uint32_t>(fixedSlots);
  entry.envSize = outLayout.fixedEnvSize;
  rootEnvSize_ = outLayout.fixedEnvSize;
  return true;
}

bool DirectFuncEmitter::prepareGeneratorOuter(
    std::unique_ptr<GeneratorLayout> &ownedGenLayout,
    std::unique_ptr<DirectBatchTransaction::StagedFunctionDebugData>
        &innerDebugData) {
  ownedGenLayout = std::make_unique<GeneratorLayout>();
  if (!buildGeneratorLayout(*ownedGenLayout))
    return false;
  genLayout_ = ownedGenLayout.get();

  innerFuncID_ = modCtx_.bm.getNumFunctions();
  modCtx_.bm.addFunction();

  DirectPendingFunc innerPending{};
  innerPending.funcID = innerFuncID_;
  innerPending.kind = DirectFuncKind::Regular;
  innerPending.genRole = DirectGenRole::GeneratorInner;
  innerPending.funcNode = funcNode_;
  innerPending.parentNode = parentNode_;
  innerPending.overrideSourceRange = getFuncSourceRange();
  innerPending.incomingEnvDepth = ownedGenLayout->genEnvDepth;
  innerPending.parentDirectScopeID = ownedGenLayout->genScopeID;
  innerPending.parentScopeTable = &modCtx_.scopeTable;
  innerPending.incomingCapturedState = curCapturedState_;
  innerPending.isGlobalProgram = false;
  innerPending.isEval = false;
  innerPending.isLazyRoot = false;
  innerPending.isLazyStub = false;
  if (isAsyncOuter()) {
    innerPending.originalName = makeDirectAnonName(
        originalName_.isValid() ? originalName_.str() : llvh::StringRef(""));
  } else {
    innerPending.originalName =
        originalName_.isValid() ? originalName_ : makeDirectAnonName("");
  }

  innerDebugData =
      std::make_unique<DirectBatchTransaction::StagedFunctionDebugData>();
  // Emit inner synchronously BEFORE taking outer's LiteralBufferSnapshot so an
  // outer-only normal->wide retry never truncates inner's literals. Swap
  // prepass maps in and back out with zero copies.
  DirectFuncEmitter innerEmitter(
      modCtx_, innerPending, ownedGenLayout.get(), innerDebugData.get());
  swapPrepassState(innerEmitter);
  std::unique_ptr<BytecodeFunction> innerBcFunc = innerEmitter.emit();
  swapPrepassState(innerEmitter);
  if (!innerBcFunc)
    return false;

  if (innerDebugData->locations.empty()) {
    innerDebugData.reset();
  }

  modCtx_.tx.stagedFunctions.push_back(
      DirectBatchTransaction::StagedFunction{
          innerFuncID_, std::move(innerBcFunc)});

  const uint32_t maxSpill = innerEmitter.getMaxSpillSlots();
  const uint64_t totalSlots =
      uint64_t(ownedGenLayout->fixedEnvSize) + uint64_t(maxSpill);
  if (totalSlots > 65536) {
    context_.getSourceErrorManager().error(
        getFuncSourceRange().Start, "Error encoding bytecode");
    return false;
  }

  // Reacquire ScopeEntry by index (never across vector growth while inner
  // emitted nested scopes) and extend slotDecls to match final envSize.
  DirectScopeTable::ScopeEntry &genEntry =
      modCtx_.scopeTable.scopes[ownedGenLayout->genScopeID - 1];
  for (uint32_t i = 0; i < maxSpill; ++i) {
    genEntry.slotDecls.push_back(nullptr);
  }
  genEntry.envSize = static_cast<uint32_t>(totalSlots);
  finalGenEnvSize_ = genEntry.envSize;
  rootEnvSize_ = finalGenEnvSize_;
  return true;
}

void DirectFuncEmitter::emitEnsureObject(
    uint32_t valReg,
    llvh::StringRef errorMsg) {
  UniqueString *msgStr =
      context_.getIdentifier(errorMsg).getUnderlyingPointer();
  uint32_t discardReg = allocTemp();
  emitBuiltinCallVals(
      discardReg,
      BuiltinMethod::HermesBuiltin_ensureObject,
      {ExprVal::makeReg(valReg, /* isTemp */ false),
       ExprVal::makeString(msgStr)});
  freeTemp(discardReg);
}

void DirectFuncEmitter::emitMakeIterResult(
    uint32_t dstReg,
    uint32_t valReg,
    bool done) {
  assert(
      dstReg != valReg &&
      "emitMakeIterResult overwrites dstReg before reading valReg");

  const size_t idx = done ? 1 : 0;
  IterResultShapeCache &cache = gen_->iterResultShapes[idx];
  if (!cache.valid) {
    uint32_t valueKeyID = modCtx_.getOrAddIdentifierID("value");
    uint32_t doneKeyID = modCtx_.getOrAddIdentifierID("done");
    DirectLiteralElem keys[2] = {
        DirectLiteralElem::makeString(valueKeyID),
        DirectLiteralElem::makeString(doneKeyID),
    };
    DirectLiteralElem vals[2] = {
        DirectLiteralElem::makeUndefined(),
        done ? DirectLiteralElem::makeTrue() : DirectLiteralElem::makeFalse(),
    };
    auto [shapeIdx, valOff] = modCtx_.bm.appendObjectLiteralBuffer(keys, vals);
    cache.valid = true;
    cache.shapeIdx = shapeIdx;
    cache.valOff = valOff;
  }

  if (cache.shapeIdx <= UINT16_MAX && cache.valOff <= UINT16_MAX) {
    emitNewObjectWithBuffer(
        dstReg,
        static_cast<uint16_t>(cache.shapeIdx),
        static_cast<uint16_t>(cache.valOff));
  } else {
    emitNewObjectWithBufferLong(dstReg, cache.shapeIdx, cache.valOff);
  }
  emitPutOwnBySlotIdx(dstReg, valReg, /* slotIdx */ 0);
}

void DirectFuncEmitter::emitGeneratorOrAsyncOuterBody() {
  assert(isAnyGeneratorOuter() && genLayout_ && "Outer requires layout");
  const bool asyncOuter = isAsyncOuter();
  curLoc_ = getFuncSourceRange().Start;

  // 1. Create genEnv (finalGenEnvSize_ includes inner spill slots).
  if (incomingEnvDepth_ == 0) {
    emitCreateTopLevelEnvironment(rootEnvReg_, finalGenEnvSize_);
  } else if (finalGenEnvSize_ <= UINT8_MAX) {
    emitCreateFunctionEnvironment(rootEnvReg_, finalGenEnvSize_);
  } else {
    bool parentIsTemp = false;
    uint32_t parentTmp = getParentEnvReg(0, parentIsTemp);
    emitCreateEnvironment(rootEnvReg_, parentTmp, finalGenEnvSize_);
    if (parentIsTemp)
      freeTemp(parentTmp);
  }
  hasRootEnvPublished_ = true;
  curLexScope_ = semInfo_->getParameterScope();
  recordScopeTransitionDebugLoc();

  if (emitAsyncBreakCheck_) {
    emitAsyncBreakCheck();
  }

  // 2. Non-arrow generator/async functions capture $this / $newTarget /
  //    $arguments into genEnv; arrow async (`async () =>`) inherits parent
  //    slots.
  if (!isArrowLike_) {
    assert(thisReg_ != kInvalidReg && "non-arrow outer needs thisReg_");
    if (strictMode_) {
      emitLoadParam(thisReg_, 0);
    } else {
      emitLoadThisNS(thisReg_);
    }
    assert(curCapturedState_.thisSlot.isValid());
    emitStoreToEnv(rootEnvReg_, curCapturedState_.thisSlot.slot, thisReg_);

    if (curCapturedState_.newTargetSlot.isValid() &&
        curCapturedState_.newTargetSlot.envDepth == incomingEnvDepth_ + 1) {
      uint32_t ntTmp = allocTemp();
      emitGetNewTarget(ntTmp);
      emitStoreToEnv(rootEnvReg_, curCapturedState_.newTargetSlot.slot, ntTmp);
      freeTemp(ntTmp);
    }

    if (ownsArgumentsSlot_) {
      assert(argsReg_ != kInvalidReg && "non-arrow outer needs argsReg_");
      emitLoadConstUndefined(argsReg_);
      if (strictMode_ || !semInfo_->simpleParameterList) {
        emitReifyArgumentsStrict(argsReg_);
      } else {
        emitReifyArgumentsLoose(argsReg_);
      }
      emitStoreToEnv(
          rootEnvReg_, curCapturedState_.argumentsSlot.slot, argsReg_);
    }
  }

  // 3. Parameter & declaration handling:
  //    - AsyncOuter captures raw incoming params synchronously (non-throwing)
  //      so defaults/destructuring reject via spawnAsync's Promise.
  //    - Sync GeneratorOuter evaluates params and instantiates body decls
  //      synchronously before CreateGenerator (ES2023 §10.2.11 + §27.5.3.1).
  if (asyncOuter) {
    if (!genLayout_->rawParamSlots.empty()) {
      uint32_t paramTmp = allocTemp();
      for (uint32_t i = 0; i < genLayout_->rawParamSlots.size(); ++i) {
        const uint32_t encodedIdx = i + 1;
        if (encodedIdx <= UINT8_MAX) {
          emitLoadParam(paramTmp, static_cast<uint8_t>(encodedIdx));
        } else {
          emitLoadParamLong(paramTmp, encodedIdx);
        }
        emitStoreToEnv(rootEnvReg_, genLayout_->rawParamSlots[i], paramTmp);
      }
      freeTemp(paramTmp);
    }
    if (genLayout_->rawRestSlot != UINT32_MAX) {
      const uint32_t restIndex =
          static_cast<uint32_t>(genLayout_->rawParamSlots.size());
      uint32_t restTmp = allocTemp();
      emitBuiltinCallVals(
          restTmp,
          BuiltinMethod::HermesBuiltin_copyRestArgs,
          {ExprVal::makeNumber(static_cast<double>(restIndex))});
      emitStoreToEnv(rootEnvReg_, genLayout_->rawRestSlot, restTmp);
      freeTemp(restTmp);
    }
  } else {
    emitParameters();
    if (hitWideModeLimit_)
      return;
    curLexScope_ = semInfo_->getFunctionBodyScope();
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(semInfo_->getFunctionBodyScope());
    if (hitWideModeLimit_)
      return;
  }

  // 4. Initialize $state = SuspendedStart (0) and $resumeIdx = 0.
  {
    bool zeroIsTemp = false;
    uint32_t zeroReg = getConstReg(ExprVal::makeNumber(0.0), zeroIsTemp);
    emitStoreToEnv(rootEnvReg_, genLayout_->stateSlot, zeroReg);
    emitStoreToEnv(rootEnvReg_, genLayout_->resumeIdxSlot, zeroReg);
    if (zeroIsTemp)
      freeTemp(zeroReg);
  }

  // 5. Create generator object; async outer wraps it in spawnAsync(gen).
  uint32_t genReg = allocTemp();
  emitCreateGenerator(genReg, rootEnvReg_, innerFuncID_);
  if (asyncOuter) {
    uint32_t promReg = allocTemp();
    emitCallBuiltin1(promReg, BuiltinMethod::HermesBuiltin_spawnAsync, genReg);
    freeTemp(genReg);
    emitRet(promReg);
    freeTemp(promReg);
  } else {
    emitRet(genReg);
    freeTemp(genReg);
  }
  blockTerminated_ = true;
}

void DirectFuncEmitter::emitAsyncInnerParameters() {
  assert(isGeneratorInner() && genLayout_ && isFromAsyncFunction());

  // For non-simple parameter lists, initialize all parameter decls first to
  // Empty (TDZ) or undefined so default expressions referencing later params
  // observe TDZ / undefined accurately.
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
      assert(st.kind == DeclStorage::Kind::EnvSlot);
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForDepth(st.envDepth, envIsTemp);
      emitStoreToEnv(envReg, st.index, initTmp);
      if (envIsTemp)
        freeTemp(envReg);
      if (enableTDZ_) {
        curTdzState_[packPhysicalBindingID(st)] = TdzState::Uninit;
      }
    }
    freeTemp(initTmp);
  }

  uint32_t paramIndex = 0;
  for (ESTree::Node &elem : ESTree::getParams(funcNode_)) {
    ScopedLocChange paramSlc(curLoc_, elem.getDebugLoc());
    ESTree::Node *param = &elem;
    ESTree::Node *init = nullptr;

    if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(param);
        idNode && idNode->_name == kw_.identThis) {
      continue;
    }

    if (auto *rest = llvh::dyn_cast<ESTree::RestElementNode>(param)) {
      assert(genLayout_->rawRestSlot != UINT32_MAX);
      uint32_t restReg = allocTemp();
      emitLoadFromEnv(restReg, rootEnvReg_, genLayout_->rawRestSlot);
      emitDestructuringStore(rest->_argument, restReg, /* isDeclInit */ true);
      freeTemp(restReg);
      break;
    }

    if (auto *assign = llvh::dyn_cast<ESTree::AssignmentPatternNode>(param)) {
      param = assign->_left;
      init = assign->_right;
    }

    assert(paramIndex < genLayout_->rawParamSlots.size());
    uint32_t valReg = allocTemp();
    emitLoadFromEnv(valReg, rootEnvReg_, genLayout_->rawParamSlots[paramIndex]);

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

void DirectFuncEmitter::emitGenReturn(uint32_t resReg) {
  assert(isGeneratorInner() && genLayout_ && surroundingTry_);
  assert(
      surroundingTry_->genReturnTarget &&
      "surroundingTry_->genReturnTarget must be valid inside GeneratorInner");
  if (SurroundingTry *cleanup = surroundingTry_->nearestCleanup) {
    mergeFinEntryTdz(*cleanup);
  }
  emitStoreToEnv(rootEnvReg_, genLayout_->handoffValSlot, resReg);
  emitJmpTo(*surroundingTry_->genReturnTarget);
  blockTerminated_ = true;
}

void DirectFuncEmitter::emitGenTransfer(
    const GotoLabel &label,
    bool isContinue,
    DirectLabel &directTarget) {
  assert(isGeneratorInner() && genLayout_);
  const uint32_t targetDepth =
      isContinue ? label.continueCleanupDepth : label.breakCleanupDepth;
  SurroundingTry *innermost =
      surroundingTry_ ? surroundingTry_->nearestCleanup : nullptr;
  if (!innermost || innermost->cleanupDepth <= targetDepth) {
    emitJmpTo(directTarget);
    blockTerminated_ = true;
    return;
  }

  // Register `(labelIndex, isContinue)` in the function-wide transfer table
  // (resolved when the owning ScopedLabel exits).
  const uint64_t key = packTransferKey(label.labelIndex, isContinue);
  uint32_t tid = UINT32_MAX;
  for (uint32_t i = 0; i < gen_->transferTargets.size(); ++i) {
    if (gen_->transferTargets[i].key == key) {
      tid = i;
      break;
    }
  }
  if (tid == UINT32_MAX) {
    tid = static_cast<uint32_t>(gen_->transferTargets.size());
    gen_->transferTargets.push_back(
        TransferTargetEntry{key, DirectLabel::kUnbound});
  }

  mergeFinEntryTdz(*innermost);
  // Load single-use `3 + tid` directly into genScratchReg_ (avoiding permanent
  // prologue register caching inside loops).
  emitLoadConstNumber(genScratchReg_, static_cast<double>(3 + tid));
  emitStoreToEnv(rootEnvReg_, innermost->finKindSlot, genScratchReg_);
  emitStoreConstNumToGenEnv(
      innermost->finValSlot, static_cast<double>(targetDepth));
  emitJmpTo(*innermost->finBodyLabel);
  blockTerminated_ = true;
}

void DirectFuncEmitter::enterGenCleanupTry(
    SurroundingTry &tryObj,
    const ESTree::Node *astNode,
    DirectLabel &finBodyLabel,
    DirectLabel &genReturnLabel) {
  assert(isGeneratorInner() && genLayout_);
  CleanupSlotPair pair{};
  const auto &slots = genLayout_->cleanupSlots;
  const size_t n = slots.size();
  if (n > 0) {
    const size_t cur = gen_->cleanupCursor % n;
    const size_t prev = (cur + n - 1) % n;
    if (slots[cur].first == astNode) {
      pair = slots[cur].second;
      gen_->cleanupCursor = (cur + 1) % n;
    } else if (slots[prev].first == astNode) {
      pair = slots[prev].second;
      gen_->cleanupCursor = prev;
    } else if (n <= 16) {
      for (size_t i = 0; i < n; ++i) {
        if (slots[i].first == astNode) {
          pair = slots[i].second;
          gen_->cleanupCursor = (i + 1) % n;
          break;
        }
      }
    } else {
      if (gen_->cleanupSlotMap.empty()) {
        gen_->cleanupSlotMap.reserve(n);
        for (const auto &entry : slots) {
          gen_->cleanupSlotMap[entry.first] = entry.second;
        }
      }
      auto it = gen_->cleanupSlotMap.find(astNode);
      if (it != gen_->cleanupSlotMap.end()) {
        pair = it->second;
      }
    }
  }
  assert(
      pair.finKindSlot != UINT32_MAX &&
      "cleanup construct missing pre-allocated (finKind, finVal) slots");
  tryObj.finKindSlot = pair.finKindSlot;
  tryObj.finValSlot = pair.finValSlot;
  tryObj.finBodyLabel = &finBodyLabel;
  tryObj.genReturnLabel = &genReturnLabel;
  tryObj.parentCleanup =
      surroundingTry_ ? surroundingTry_->nearestCleanup : nullptr;
  tryObj.nearestCleanup = &tryObj;
  tryObj.cleanupDepth =
      tryObj.parentCleanup ? tryObj.parentCleanup->cleanupDepth + 1 : 1;
  tryObj.genReturnTarget = &genReturnLabel;
  tryObj.savedEntryState = CleanupEntryState{
      curLexScope_,
      curDirectScopeID_,
      curEnvReg_,
      curEnvDepth_,
      envStack_.size()};
  tryObj.hasFinEntryTdz = false;
  tryObj.finEntryTdz.clear();
  enterTry(tryObj, {});
}

void DirectFuncEmitter::mergeFinEntryTdz(SurroundingTry &tryObj) {
  if (!enableTDZ_)
    return;
  if (!tryObj.hasFinEntryTdz) {
    tryObj.finEntryTdz = curTdzState_;
    tryObj.hasFinEntryTdz = true;
  } else {
    joinTdzState(tryObj.finEntryTdz, curTdzState_);
    degradeUninitToMaybeInit(tryObj.finEntryTdz);
  }
}

void DirectFuncEmitter::beginCleanupBody(SurroundingTry &tryObj) {
  assert(isGeneratorInner() && genLayout_ && tryObj.finBodyLabel);

  // Exceptional predecessor (`catchLabel`): store finKind = 1, finVal = ex.
  bindLabel(tryObj.catchLabel);
  finalizeTryHandlers(tryObj);
  curTdzState_ = tryObj.catchTdzState;
  mergeFinEntryTdz(tryObj);
  emitCatch(genScratchReg_);
  emitStoreConstNumToGenEnv(tryObj.finKindSlot, 1.0);
  emitStoreToEnv(rootEnvReg_, tryObj.finValSlot, genScratchReg_);
  emitJmpTo(*tryObj.finBodyLabel);

  // Generator return predecessor (`genReturnLabel`): consume $handoffVal
  // immediately before any suspending code in the cleanup body runs.
  bindLabel(*tryObj.genReturnLabel);
  curTdzState_ = tryObj.catchTdzState;
  mergeFinEntryTdz(tryObj);
  emitLoadFromEnv(genScratchReg_, rootEnvReg_, genLayout_->handoffValSlot);
  emitStoreConstNumToGenEnv(tryObj.finKindSlot, 2.0);
  emitStoreToEnv(rootEnvReg_, tryObj.finValSlot, genScratchReg_);
  emitJmpTo(*tryObj.finBodyLabel);

  // Bind the single cleanup body and restore canonical CleanupEntryState.
  bindLabel(*tryObj.finBodyLabel);
  curLexScope_ = tryObj.savedEntryState.lexScope;
  curDirectScopeID_ = tryObj.savedEntryState.directScopeID;
  curEnvReg_ = tryObj.savedEntryState.envReg;
  curEnvDepth_ = tryObj.savedEntryState.envDepth;
  envStack_.resize(tryObj.savedEntryState.envStackSize);
  curTdzState_ = tryObj.finEntryTdz;
  recordScopeTransitionDebugLoc();
}

void DirectFuncEmitter::emitCleanupExitDispatch(
    SurroundingTry &tryObj,
    DirectLabel &afterTry) {
  assert(isGeneratorInner() && genLayout_ && gen_->genTransferDispatchLabel);

  // Load private completion kind into genScratchReg_.
  emitLoadFromEnv(genScratchReg_, rootEnvReg_, tryObj.finKindSlot);

  // 0 (Normal) -> afterTry.
  emitJmpOnConstNum(/* equal */ true, afterTry, genScratchReg_, 0.0);

  // 1 (Throw) -> rethrow finVal_T (natively enters enclosing try/catch or
  // enclosing cleanup's catchLabel).
  DirectLabel notThrow;
  emitJmpOnConstNum(/* equal */ false, notThrow, genScratchReg_, 1.0);
  {
    uint32_t exTmp = allocTemp();
    emitLoadFromEnv(exTmp, rootEnvReg_, tryObj.finValSlot);
    emitThrow(exTmp);
    freeTemp(exTmp);
  }

  // 2 (Return) -> hand off finVal_T via $handoffVal and jump to enclosing
  // genReturnTarget.
  bindLabel(notThrow);
  DirectLabel notReturn;
  emitJmpOnConstNum(/* equal */ false, notReturn, genScratchReg_, 2.0);
  {
    assert(
        tryObj.outer && tryObj.outer->genReturnTarget &&
        "enclosing try must have a valid genReturnTarget");
    if (tryObj.parentCleanup) {
      mergeFinEntryTdz(*tryObj.parentCleanup);
    }
    emitLoadFromEnv(genScratchReg_, rootEnvReg_, tryObj.finValSlot);
    emitStoreToEnv(rootEnvReg_, genLayout_->handoffValSlot, genScratchReg_);
    emitJmpTo(*tryObj.outer->genReturnTarget);
  }

  // >= 3 (Jump(transferID)): propagate into parentCleanup if targetCleanupDepth
  // < parentCleanup->cleanupDepth, else store `tid = finKind - 3` into
  // $handoffVal and jump to L_transferDispatch.
  bindLabel(notReturn);
  if (tryObj.parentCleanup != nullptr) {
    DirectLabel terminalJump;
    uint32_t targetDepthTmp = allocTemp();
    emitLoadFromEnv(targetDepthTmp, rootEnvReg_, tryObj.finValSlot);
    bool pdTemp = false;
    uint32_t pdReg = getConstReg(
        ExprVal::makeNumber(
            static_cast<double>(tryObj.parentCleanup->cleanupDepth)),
        pdTemp);
    emitCondJmp2(
        JNotLessOp, JNotLessLongOp, terminalJump, targetDepthTmp, pdReg);
    if (pdTemp)
      freeTemp(pdReg);

    emitStoreToEnv(
        rootEnvReg_, tryObj.parentCleanup->finKindSlot, genScratchReg_);
    emitStoreToEnv(
        rootEnvReg_, tryObj.parentCleanup->finValSlot, targetDepthTmp);
    freeTemp(targetDepthTmp);
    mergeFinEntryTdz(*tryObj.parentCleanup);
    emitJmpTo(*tryObj.parentCleanup->finBodyLabel);

    bindLabel(terminalJump);
  }

  // Terminal jump: compute `tid = finKind - 3`, store into $handoffVal, jump to
  // L_transferDispatch.
  {
    bool c3Temp = false;
    uint32_t c3 = getConstReg(ExprVal::makeNumber(3.0), c3Temp);
    emitSub(genScratchReg_, genScratchReg_, c3);
    if (c3Temp)
      freeTemp(c3);
  }
  emitStoreToEnv(rootEnvReg_, genLayout_->handoffValSlot, genScratchReg_);
  emitJmpTo(*gen_->genTransferDispatchLabel);
}

void DirectFuncEmitter::emitGenLoopCloseCleanup(
    SurroundingTry &tryObj,
    DirectLabel &exitLabel,
    uint32_t iterReg,
    uint32_t srcOrNextReg,
    bool isAsync,
    bool needsOverloadYield,
    bool guardUndefined) {
  beginCleanupBody(tryObj);
  DirectLabel closeNonThrow;
  DirectLabel closeDone;
  if (guardUndefined) {
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, closeDone, iterReg);
  }
  emitLoadFromEnv(genScratchReg_, rootEnvReg_, tryObj.finKindSlot);
  emitJmpOnConstNum(/* equal */ false, closeNonThrow, genScratchReg_, 1.0);
  if (isAsync) {
    emitAsyncIteratorCloseSlow(
        iterReg, /* ignoreInnerException */ true, needsOverloadYield);
  } else {
    emitIteratorClose(iterReg, srcOrNextReg, /* ignoreInnerException */ 1);
  }
  emitJmpTo(closeDone);
  bindLabel(closeNonThrow);
  if (isAsync) {
    emitAsyncIteratorCloseSlow(
        iterReg, /* ignoreInnerException */ false, needsOverloadYield);
  } else {
    emitIteratorClose(iterReg, srcOrNextReg, /* ignoreInnerException */ 0);
  }
  bindLabel(closeDone);
  emitCleanupExitDispatch(tryObj, exitLabel);
}

void DirectFuncEmitter::emitGeneratorInnerBody() {
  assert(isGeneratorInner() && genLayout_ && "GeneratorInner requires layout");

  enum GenLbl {
    kEnterDispatch,
    kCompleteReturn,
    kSuspendedStartAbrupt,
    kStartReturn,
    kCompleted,
    kCompletedNotThrow,
    kCompletedNext,
    kDispatch,
    kThrowExecuting,
    kTransferDispatch,
    kNumGenLabels,
  };
  DirectLabel L[kNumGenLabels];
  gen_->genTransferDispatchLabel = &L[kTransferDispatch];

  // Seed genResumeLabels[0] = L_case0 BEFORE body emission so suspension
  // points start at index 1.
  gen_->genResumeLabels.clear();
  gen_->genResumeLabels.emplace_back();

  // === Entry dispatch (strictly non-throwing, line=0 gaps before L_case0) ===
  {
    ScopedSyntheticGenCode synthEntry(*this);
    emitGetParentEnvironment(rootEnvReg_, 0);
    emitLoadParam(actionReg_, 1);
    emitLoadParam(valueReg_, 2);
    emitLoadFromEnv(genScratchReg_, rootEnvReg_, genLayout_->stateSlot);

    // 1. Executing (2) -> throw TypeError WITHOUT mutating $state.
    emitJmpOnConstNum(
        /* equal */ true,
        L[kThrowExecuting],
        genScratchReg_,
        static_cast<double>(kGenStateExecuting));

    // 2. Completed (3) -> L_completed.
    emitJmpOnConstNum(
        /* equal */ true,
        L[kCompleted],
        genScratchReg_,
        static_cast<double>(kGenStateCompleted));

    // 3. SuspendedStart (0): Throw/Return jump to post-body cold exit.
    emitJmpOnConstNum(
        /* equal */ false,
        L[kEnterDispatch],
        genScratchReg_,
        static_cast<double>(kGenStateSuspendedStart));
    emitJmpOnConstNum(
        /* equal */ false,
        L[kSuspendedStartAbrupt],
        actionReg_,
        static_cast<double>(kGenStateSuspendedStart));

    bindLabel(L[kEnterDispatch]);
    emitStoreConstNumToGenEnv(
        genLayout_->stateSlot, static_cast<double>(kGenStateExecuting));
    if (genLayout_->hasSuspensions) {
      emitJmpTo(L[kDispatch]);
    }
  }

  // === Outermost generator body try [L_case0 .. L_bodyEnd) -> L_uncaught ===
  SurroundingTry outerTry{};
  outerTry.genReturnTarget = &L[kCompleteReturn];
  outerTry.skipCatchTdzMerge = true;
  enterTry(outerTry, {});

  bindLabel(gen_->genResumeLabels[0]);
  hasRootEnvPublished_ = true;
  curLoc_ = getFuncSourceRange().Start;

  if (!genLayout_->hasSuspensions) {
    emitColdAsyncBreakCheck();
  }

  if (isFromAsyncFunction()) {
    curLexScope_ = semInfo_->getParameterScope();
    recordScopeTransitionDebugLoc();
    emitAsyncInnerParameters();
    if (!hitWideModeLimit_) {
      curLexScope_ = semInfo_->getFunctionBodyScope();
      recordScopeTransitionDebugLoc();
      emitScopeDeclarations(semInfo_->getFunctionBodyScope());
    }
  } else {
    curLexScope_ = semInfo_->getFunctionBodyScope();
    recordScopeTransitionDebugLoc();
    curTdzState_ = genLayout_->initialBodyTdz;
  }

  if (!hitWideModeLimit_) {
    if (auto *block = ESTree::getBlockStatement(funcNode_)) {
      for (ESTree::Node &stmt : block->_body) {
        genStatement(&stmt);
        if (hitWideModeLimit_)
          break;
      }
    } else if (
        auto *af =
            llvh::dyn_cast<ESTree::ArrowFunctionExpressionNode>(funcNode_)) {
      ExprVal res = genExpr(af->_body);
      if (!hitWideModeLimit_) {
        bool resIsTemp = false;
        uint32_t resReg = materializeToReg(res, resIsTemp);
        emitGenReturn(resReg);
        if (resIsTemp)
          freeTemp(resReg);
      }
    }
  }
  if (hitWideModeLimit_)
    return;

  // Implicit body fallthrough -> return undefined (anchored at closing-brace
  // source location matching emitEpilogue & ESTreeIRGen::emitFunctionEpilogue).
  if (!blockTerminated_) {
    curLexScope_ = semInfo_->getFunctionBodyScope();
    SMLoc endLoc =
        SourceErrorManager::convertEndToLocation(getFuncSourceRange());
    ScopedLocChange endSlc(curLoc_, endLoc);
    recordScopeTransitionDebugLoc();
    emitStoreUndefToGenEnv(genLayout_->handoffValSlot);
    emitJmpTo(L[kCompleteReturn]);
  }

  leaveTry(outerTry);

  // === Cold post-body exits (inside ScopedSyntheticGenCode with explicit
  //     statement=0 root-scoped records on AsyncBreakCheck & cold Throws) ===
  {
    ScopedSyntheticGenCode synthCold(*this);

    // 1. L_uncaught: catch any unhandled exception, mark Completed, rethrow.
    bindLabel(outerTry.catchLabel);
    finalizeTryHandlers(outerTry);
    emitCatch(genScratchReg_);
    emitStoreConstNumToGenEnv(
        genLayout_->stateSlot, static_cast<double>(kGenStateCompleted));
    emitColdThrow(genScratchReg_);

    // 2. L_completeReturn: mark Completed and return {value: $handoffVal, done:
    //    true}.
    bindLabel(L[kCompleteReturn]);
    emitStoreConstNumToGenEnv(
        genLayout_->stateSlot, static_cast<double>(kGenStateCompleted));
    {
      uint32_t retValTmp = allocTemp();
      emitLoadFromEnv(retValTmp, rootEnvReg_, genLayout_->handoffValSlot);
      emitMakeIterResult(genScratchReg_, retValTmp, /* done */ true);
      freeTemp(retValTmp);
      emitRet(genScratchReg_);
    }

    // 3. L_suspendedStartAbrupt: Throw or Return before body has started.
    bindLabel(L[kSuspendedStartAbrupt]);
    emitStoreConstNumToGenEnv(
        genLayout_->stateSlot, static_cast<double>(kGenStateCompleted));
    emitJmpOnConstNum(
        /* equal */ false,
        L[kStartReturn],
        actionReg_,
        static_cast<double>(static_cast<uint8_t>(Action::Throw)));
    emitColdThrow(valueReg_);
    bindLabel(L[kStartReturn]);
    emitMakeIterResult(genScratchReg_, valueReg_, /* done */ true);
    emitRet(genScratchReg_);

    // 4. L_completed: generator already Completed.
    bindLabel(L[kCompleted]);
    emitJmpOnConstNum(
        /* equal */ false,
        L[kCompletedNotThrow],
        actionReg_,
        static_cast<double>(static_cast<uint8_t>(Action::Throw)));
    emitColdThrow(valueReg_);

    bindLabel(L[kCompletedNotThrow]);
    emitJmpOnConstNum(
        /* equal */ false,
        L[kCompletedNext],
        actionReg_,
        static_cast<double>(static_cast<uint8_t>(Action::Return)));
    emitMakeIterResult(genScratchReg_, valueReg_, /* done */ true);
    emitRet(genScratchReg_);

    bindLabel(L[kCompletedNext]);
    {
      bool undefTemp = false;
      uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefTemp);
      emitMakeIterResult(genScratchReg_, undefReg, /* done */ true);
      if (undefTemp)
        freeTemp(undefReg);
      emitRet(genScratchReg_);
    }

    // 5. L_dispatch (emitted iff layout.hasSuspensions, placed BEFORE
    //    L_throwExecuting).
    size_t dispatchSwitchIdx = SIZE_MAX;
    if (genLayout_->hasSuspensions) {
      bindLabel(L[kDispatch]);
      emitColdAsyncBreakCheck();
      emitLoadFromEnv(genScratchReg_, rootEnvReg_, genLayout_->resumeIdxSlot);
      const uint32_t maxIdx =
          static_cast<uint32_t>(gen_->genResumeLabels.size() - 1);
      offset_t swOff = emitUIntSwitchImm(genScratchReg_, 0, 0, 0, maxIdx);
      UIntSwitchRecord rec{};
      rec.instBodyOff = swOff;
      rec.minVal = 0;
      rec.targetBodyOffs.reserve(gen_->genResumeLabels.size());
      for (const DirectLabel &lbl : gen_->genResumeLabels) {
        assert(
            lbl.offset != DirectLabel::kUnbound &&
            "every resume label must be bound before L_dispatch");
        rec.targetBodyOffs.push_back(lbl.offset);
      }
      dispatchSwitchIdx = uintSwitches_.size();
      uintSwitches_.push_back(std::move(rec));
    }

    // 6. L_throwExecuting: re-entrancy TypeError (placed AFTER L_dispatch).
    bindLabel(L[kThrowExecuting]);
    if (gen_->transferTargets.empty() &&
        !L[kTransferDispatch].patchList.empty()) {
      for (uint32_t instLoc : L[kTransferDispatch].patchList) {
        patchAddr32(instLoc, L[kThrowExecuting].offset);
      }
      L[kTransferDispatch].patchList.clear();
    }
    if (dispatchSwitchIdx != SIZE_MAX) {
      uintSwitches_[dispatchSwitchIdx].defaultBodyOff =
          L[kThrowExecuting].offset;
    }
    {
      ScopedSyntheticExplicitDebug explicitThrow(*this);
      emitThrowTypeError(
          "Generator functions may not be called on executing generators");
    }

    // 7. L_transferDispatch (emitted iff !transferTargets.empty()).
    if (!gen_->transferTargets.empty()) {
      bindLabel(L[kTransferDispatch]);
      emitLoadFromEnv(genScratchReg_, rootEnvReg_, genLayout_->handoffValSlot);
      const uint32_t maxTid =
          static_cast<uint32_t>(gen_->transferTargets.size() - 1);
      offset_t swOff = emitUIntSwitchImm(genScratchReg_, 0, 0, 0, maxTid);
      UIntSwitchRecord rec{};
      rec.instBodyOff = swOff;
      rec.defaultBodyOff = L[kThrowExecuting].offset;
      rec.minVal = 0;
      rec.targetBodyOffs.reserve(gen_->transferTargets.size());
      for (const TransferTargetEntry &te : gen_->transferTargets) {
        assert(
            te.resolvedOffset != DirectLabel::kUnbound &&
            "every transfer target must be resolved before L_transferDispatch");
        rec.targetBodyOffs.push_back(te.resolvedOffset);
      }
      uintSwitches_.push_back(std::move(rec));
    }
  }
}

ExprVal DirectFuncEmitter::emitYieldPoint(
    uint32_t yieldValReg,
    bool yieldValOwnedTemp,
    bool isDelegated,
    YieldResumeMode mode,
    uint32_t dstReg) {
  assert(isGeneratorInner() && genLayout_ && "emitYieldPoint requires inner");

  // Save current debugger scoping tuple to restore cleanly after reload.
  sema::LexicalScope *savedLexScope = curLexScope_;
  DirectScopeID savedDirectScopeID = curDirectScopeID_;
  uint32_t savedEnvReg = curEnvReg_;

  // 1. Collect sorted unique live temp + active loop fixed registers to spill.
  //    Insertion sort keeps small register sets fast without instantiating
  //    std::sort's introsort/heapsort templates.
  llvh::SmallVector<uint32_t, 16> spillRegs;
  auto insertSortedUnique = [&](uint32_t r) {
    if (yieldValOwnedTemp && r == yieldValReg)
      return;
    size_t pos = spillRegs.size();
    while (pos > 0 && spillRegs[pos - 1] > r) {
      --pos;
    }
    if (pos > 0 && spillRegs[pos - 1] == r)
      return;
    spillRegs.insert(spillRegs.begin() + pos, r);
  };
  for (uint32_t r : gen_->liveTempRegs) {
    insertSortedUnique(r);
  }
  for (uint32_t r : gen_->activeFixedRegs) {
    insertSortedUnique(r);
  }

  if (spillRegs.size() > maxSpillSlots_) {
    maxSpillSlots_ = static_cast<uint32_t>(spillRegs.size());
  }

  // 2. Suspend sequence (retains yield/await source location, statementCount_,
  //    and active scope so cached-constant yields still hit line breakpoints).
  for (uint32_t i = 0; i < spillRegs.size(); ++i) {
#ifndef NDEBUG
    assert(
        (hitWideModeLimit_ || encodingOverflow_ ||
         debugWrittenRegs_.count(spillRegs[i])) &&
        "Cannot spill unwritten register across yield/await");
#endif
    emitStoreToEnv(rootEnvReg_, genLayout_->spillBaseSlot + i, spillRegs[i]);
  }

  const uint32_t resumeIdx =
      static_cast<uint32_t>(gen_->genResumeLabels.size());
  gen_->genResumeLabels.emplace_back();

  // Load unique single-use resumeIdx directly into genScratchReg_ instead of
  // caching into a permanent prologue register inside loops.
  emitLoadConstNumber(genScratchReg_, static_cast<double>(resumeIdx));
  emitStoreToEnv(rootEnvReg_, genLayout_->resumeIdxSlot, genScratchReg_);
  emitStoreConstNumToGenEnv(
      genLayout_->stateSlot, static_cast<double>(kGenStateSuspendedYield));

  if (isDelegated) {
    emitRet(yieldValReg);
  } else {
    emitMakeIterResult(genScratchReg_, yieldValReg, /* done */ false);
    emitRet(genScratchReg_);
  }

  // 3. Resume sequence (inside ScopedSyntheticGenCode ONLY for the reload loop
  //    while env registers are being restored).
  {
    ScopedSyntheticGenCode synthReload(*this);
    bindLabel(gen_->genResumeLabels[resumeIdx]);
    if (yieldValOwnedTemp) {
      freeTemp(yieldValReg);
    }
    for (uint32_t i = 0; i < spillRegs.size(); ++i) {
      emitLoadFromEnv(spillRegs[i], rootEnvReg_, genLayout_->spillBaseSlot + i);
    }
  }

  curLexScope_ = savedLexScope;
  curDirectScopeID_ = savedDirectScopeID;
  curEnvReg_ = savedEnvReg;
  hasRootEnvPublished_ = true;

  if (mode == YieldResumeMode::RawAction) {
    recordScopeTransitionDebugLoc();
    return ExprVal::makeVoid();
  }

  // 4. Standard resume dispatch: Throw -> rethrow (inside active HBC range);
  //    Return -> $handoffVal + Jmp *genReturnTarget; Next -> fresh result reg.
  //    Emit with statement = 0 while retaining valid source location and scope
  //    so stepping into a subsequent .next() lands directly on the next user
  //    statement.
  const uint32_t savedStmt = statementCount_;
  statementCount_ = 0;
  recordScopeTransitionDebugLoc();

  DirectLabel L_notThrow;
  DirectLabel L_next;
  emitJmpOnConstNum(
      /* equal */ false,
      L_notThrow,
      actionReg_,
      static_cast<double>(static_cast<uint8_t>(Action::Throw)));
  emitThrow(valueReg_);

  bindLabel(L_notThrow);
  emitJmpOnConstNum(
      /* equal */ false,
      L_next,
      actionReg_,
      static_cast<double>(static_cast<uint8_t>(Action::Return)));
  emitGenReturn(valueReg_);

  bindLabel(L_next);
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitMov(dst, valueReg_);
  statementCount_ = savedStmt;
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::genYieldExpr(
    ESTree::YieldExpressionNode *yieldNode,
    uint32_t dstReg) {
  if (yieldNode->_delegate) {
    return genYieldStarExpr(yieldNode, dstReg);
  }
  ScopedLocChange slc(curLoc_, yieldNode->getDebugLoc());

  uint32_t valReg = kInvalidReg;
  bool valOwnedTemp = false;
  if (yieldNode->_argument) {
    ExprVal argVal = genExpr(yieldNode->_argument);
    valReg = materializeToReg(argVal, valOwnedTemp);
  } else {
    valReg = getConstReg(ExprVal::makeUndefined(), valOwnedTemp);
  }

  return emitYieldPoint(
      valReg,
      valOwnedTemp,
      /* isDelegated */ false,
      YieldResumeMode::Standard,
      dstReg);
}

void DirectFuncEmitter::emitIteratorCloseSlow(uint32_t iterReg) {
  uint32_t retMethodReg = allocTemp();
  emitGetMethod(retMethodReg, iterReg, "return");

  DirectLabel skipClose;
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, skipClose, retMethodReg);

  uint32_t resReg = allocTemp();
  emitCallSequenceVals(resReg, retMethodReg, iterReg, {});
  emitEnsureObject(resReg, "iterator.return() did not return an object");
  freeTemp(resReg);

  bindLabel(skipClose);
  freeTemp(retMethodReg);
}

ExprVal DirectFuncEmitter::genYieldStarExpr(
    ESTree::YieldExpressionNode *yieldNode,
    uint32_t dstReg) {
  ScopedLocChange slc(curLoc_, yieldNode->getDebugLoc());

  // 1. Evaluate operand and obtain `{iterator, nextMethod}` via intrinsic
  //    `Symbol.iterator` (`GetBuiltinClosure(globalThis_Symbol).iterator`).
  ExprVal exprVal = genExpr(yieldNode->_argument);
  bool exprIsTemp = false;
  uint32_t exprReg = materializeToReg(exprVal, exprIsTemp);

  uint32_t symReg = allocTemp();
  emitGetBuiltinClosure(symReg, BuiltinMethod::globalThis_Symbol);
  uint32_t symIterReg = allocTemp();
  emitPropGetById(
      symIterReg,
      symReg,
      modCtx_.getOrAddIdentifierID("iterator"),
      /* tryGet */ false);
  freeTemp(symReg);

  uint32_t iterMethodReg = allocTemp();
  emitBuiltinCallVals(
      iterMethodReg,
      BuiltinMethod::HermesBuiltin_getMethod,
      {ExprVal::makeReg(exprReg, /* isTemp */ false),
       ExprVal::makeReg(symIterReg, /* isTemp */ false)});
  freeTemp(symIterReg);

  uint32_t iterReg = allocTemp();
  emitCallSequenceVals(iterReg, iterMethodReg, exprReg, {});
  freeTemp(iterMethodReg);
  if (exprIsTemp)
    freeTemp(exprReg);
  emitEnsureObject(iterReg, "iterator is not an object");

  uint32_t nextMethodReg = allocTemp();
  emitPropGetById(
      nextMethodReg,
      iterReg,
      modCtx_.getOrAddIdentifierID("next"),
      /* tryGet */ false);

  uint32_t receivedReg = allocTemp();
  emitLoadConstUndefined(receivedReg);
  uint32_t innerResultReg = allocTemp();

  const uint32_t doneId = modCtx_.getOrAddIdentifierID("done");
  const uint32_t valueId = modCtx_.getOrAddIdentifierID("value");

  DirectLabel L_callNext;
  DirectLabel L_doDelegatedYield;
  DirectLabel L_checkThrow;
  DirectLabel L_checkReturn;
  DirectLabel L_noThrowMethod;
  DirectLabel L_noReturnMethod;
  DirectLabel L_returnDone;
  DirectLabel L_exit;

  // 2. Call `nextMethod.call(iterator, received)` (1 argument per ES2023
  //    §15.5.5 step 7.a.i).
  bindLabel(L_callNext);
  emitCallSequenceVals(
      innerResultReg,
      nextMethodReg,
      iterReg,
      {ExprVal::makeReg(receivedReg, /* isTemp */ false)});
  emitEnsureObject(innerResultReg, "iterator.next() did not return an object");
  emitJumpIfPropTrue(innerResultReg, doneId, L_exit);
  emitJmpTo(L_doDelegatedYield);

  // 3. Single shared delegated yield point using YieldResumeMode::RawAction.
  bindLabel(L_doDelegatedYield);
  {
    ScopedExcludeFromSpill excludeRecv(*this, receivedReg);
    ScopedExcludeFromSpill excludeInner(*this, innerResultReg);
    (void)emitYieldPoint(
        innerResultReg,
        /* yieldValOwnedTemp */ false,
        /* isDelegated */ true,
        YieldResumeMode::RawAction);
  }

  // Action::Next (0): forward received value into nextMethod.
  emitJmpOnConstNum(
      /* equal */ false,
      L_checkThrow,
      actionReg_,
      static_cast<double>(static_cast<uint8_t>(Action::Next)));
  emitMov(receivedReg, valueReg_);
  emitJmpTo(L_callNext);

  auto emitDelegatedActionCall = [&](llvh::StringRef methodName,
                                     llvh::StringRef ensureMsg,
                                     DirectLabel &missingLabel,
                                     DirectLabel &doneLabel) {
    uint32_t methodReg = allocTemp();
    emitGetMethod(methodReg, iterReg, methodName);
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, missingLabel, methodReg);
    emitCallSequenceVals(
        innerResultReg,
        methodReg,
        iterReg,
        {ExprVal::makeReg(valueReg_, /* isTemp */ false)});
    freeTemp(methodReg);
    emitEnsureObject(innerResultReg, ensureMsg);
    emitJumpIfPropTrue(innerResultReg, doneId, doneLabel);
    emitJmpTo(L_doDelegatedYield);
  };

  // Action::Throw (1): delegate to `iterator.throw(valueReg_)`, or close
  // iterator and throw TypeError if `.throw` is absent.
  bindLabel(L_checkThrow);
  emitJmpOnConstNum(
      /* equal */ false,
      L_checkReturn,
      actionReg_,
      static_cast<double>(static_cast<uint8_t>(Action::Throw)));
  emitDelegatedActionCall(
      "throw",
      "iterator.throw() did not return an object",
      L_noThrowMethod,
      L_exit);
  bindLabel(L_noThrowMethod);
  emitIteratorCloseSlow(iterReg);
  emitThrowTypeError("yield* delegate must have a .throw() method");

  // Action::Return (2): delegate to `iterator.return(valueReg_)`, or return
  // immediately via `*surroundingTry_->genReturnTarget` if absent or done.
  bindLabel(L_checkReturn);
  emitDelegatedActionCall(
      "return",
      "iterator.return() did not return an object",
      L_noReturnMethod,
      L_returnDone);
  bindLabel(L_returnDone);
  {
    uint32_t retValTmp = allocTemp();
    emitPropGetById(retValTmp, innerResultReg, valueId, /* tryGet */ false);
    emitGenReturn(retValTmp);
    freeTemp(retValTmp);
  }
  bindLabel(L_noReturnMethod);
  emitGenReturn(valueReg_);

  // 4. Normal exit: return `innerResultReg.value`.
  bindLabel(L_exit);
  bool dstIsTemp = false;
  uint32_t dst = chooseDst(dstReg, dstIsTemp);
  emitPropGetById(dst, innerResultReg, valueId, /* tryGet */ false);

  freeTemp(innerResultReg);
  freeTemp(receivedReg);
  freeTemp(nextMethodReg);
  freeTemp(iterReg);
  return ExprVal::makeReg(dst, dstIsTemp);
}

ExprVal DirectFuncEmitter::emitAwaitInternal(
    uint32_t valReg,
    bool valOwnedTemp,
    bool needsOverloadYield,
    uint32_t dstReg) {
  if (needsOverloadYield) {
    uint32_t wrappedReg = allocTemp();
    emitCallBuiltin1(
        wrappedReg, BuiltinMethod::HermesBuiltin_awaitAsyncGenerator, valReg);
    if (valOwnedTemp)
      freeTemp(valReg);
    valReg = wrappedReg;
    valOwnedTemp = true;
  }
  return emitYieldPoint(
      valReg,
      valOwnedTemp,
      /* isDelegated */ false,
      YieldResumeMode::Standard,
      dstReg);
}

ExprVal DirectFuncEmitter::genAwaitExpr(
    ESTree::AwaitExpressionNode *awaitNode,
    uint32_t dstReg) {
  ScopedLocChange slc(curLoc_, awaitNode->getDebugLoc());
  ExprVal argVal = genExpr(awaitNode->_argument);
  bool argOwnedTemp = false;
  uint32_t argReg = materializeToReg(argVal, argOwnedTemp);
  return emitAwaitInternal(
      argReg,
      argOwnedTemp,
      /* needsOverloadYield */ !isFromAsyncFunction(),
      dstReg);
}

void DirectFuncEmitter::emitAsyncIteratorCloseSlow(
    uint32_t iterReg,
    bool ignoreInnerException,
    bool needsOverloadYield) {
  DirectLabel skipClose;
  SurroundingTry closeTry{};
  if (ignoreInnerException) {
    // Suppress any error/rejection from GetMethod("return"), calling return(),
    // or awaiting its result while preserving original exception in genEnv.
    enterTry(closeTry, {});
  }

  uint32_t retMethodReg = allocTemp();
  emitGetMethod(retMethodReg, iterReg, "return");
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, skipClose, retMethodReg);

  uint32_t rawResReg = allocTemp();
  emitCallSequenceVals(rawResReg, retMethodReg, iterReg, {});
  freeTemp(retMethodReg);

  ExprVal awaited;
  {
    // `iterReg` is dead once `return()` has been invoked and produced
    // `rawResReg`; exclude it from the close-result suspension spill.
    ScopedExcludeFromSpill excludeIter(*this, iterReg);
    awaited = emitAwaitInternal(
        rawResReg,
        /* valOwnedTemp */ true,
        needsOverloadYield);
  }
  if (ignoreInnerException) {
    releaseVal(awaited);
    leaveTry(closeTry);
    emitJmpTo(skipClose);

    bindLabel(closeTry.catchLabel);
    finalizeTryHandlers(closeTry);
    emitCatch(genScratchReg_);
  } else {
    bool awaitedTemp = false;
    uint32_t awaitedReg = materializeToReg(awaited, awaitedTemp);
    emitEnsureObject(awaitedReg, "iterator.return() did not return an object");
    if (awaitedTemp)
      freeTemp(awaitedReg);
  }

  bindLabel(skipClose);
}

void DirectFuncEmitter::genAsyncForOfStatement(
    ESTree::ForOfStatementNode *loop) {
  assert(isGeneratorInner() && genLayout_ && "for-await requires inner role");
  const bool needsOverloadYield = !isFromAsyncFunction();

  auto envIt = loopEnvInfo_.find(loop);
  const LoopEnvInfo *envDesc = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForInOfEnv)
      ? &envIt->second
      : nullptr;

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();

  // 1. Head TDZ scope BEFORE evaluating `rhs`.
  uint32_t rhsReg = allocTemp();
  {
    enterForInOfIterEnv(envDesc, loopScope, /* emitDecls */ false);
    ScopedActiveFixedReg activeHeadEnv(
        *this, envDesc ? envDesc->envReg : kInvalidReg);
    if (loopScope) {
      curLexScope_ = loopScope;
      recordScopeTransitionDebugLoc();
      emitScopeDeclarations(loopScope);
    }
    {
      ScopedExcludeFromSpill excludeRhs(*this, rhsReg);
      ExprVal rhsVal = genExpr(loop->_right);
      emitMaterializeInto(rhsVal, rhsReg);
      releaseVal(rhsVal);
    }
    leaveForInOfIterEnv(envDesc, prevScope);
  }

  // 2. Acquire async iterator via JS_BUILTIN HermesBuiltin_makeAsyncIterator.
  uint32_t iterReg = allocTemp();
  emitCallBuiltin1(
      iterReg, BuiltinMethod::HermesBuiltin_makeAsyncIterator, rhsReg);
  freeTemp(rhsReg);

  uint32_t nextMethodReg = allocTemp();
  emitPropGetById(
      nextMethodReg,
      iterReg,
      modCtx_.getOrAddIdentifierID("next"),
      /* tryGet */ false);

  const uint32_t doneId = modCtx_.getOrAddIdentifierID("done");
  const uint32_t valueId = modCtx_.getOrAddIdentifierID("value");

  DirectLabel getNextLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(
      *this, loop, &exitLabel, &getNextLabel, /* isClosingLoop */ true);

  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    bindLabel(getNextLabel);

    // 3. Call nextMethod.call(iterReg), await, THEN validate EnsureObject
    //    (normative ES2023 §14.7.5.6 step 5.e).
    uint32_t rawNextReg = allocTemp();
    emitCallSequenceVals(rawNextReg, nextMethodReg, iterReg, {});

    ExprVal awaitedVal = emitAwaitInternal(
        rawNextReg,
        /* valOwnedTemp */ true,
        needsOverloadYield);
    bool awaitedTemp = false;
    uint32_t nextResReg = materializeToReg(awaitedVal, awaitedTemp);
    emitEnsureObject(nextResReg, "iterator.next() did not return an object");
    emitJumpIfPropTrue(nextResReg, doneId, exitLabel);

    // 4. Read `nextResult.value` BEFORE entering forAwaitTry (a throwing
    //    `.value` getter must not close the iterator).
    uint32_t nextValReg = allocTemp();
    emitPropGetById(nextValReg, nextResReg, valueId, /* tryGet */ false);
    if (awaitedTemp)
      freeTemp(nextResReg);

    // 5. Enter forAwaitTry with canonical enclosing environment, then establish
    //    per-iteration sibling env & run emitScopeDeclarations(loopScope).
    SurroundingTry forAwaitTry{};
    DirectLabel finBodyLabel;
    DirectLabel genReturnLabel;
    enterGenCleanupTry(forAwaitTry, loop, finBodyLabel, genReturnLabel);

    {
      enterForInOfIterEnv(envDesc, loopScope, /* emitDecls */ true);
      ScopedActiveFixedReg activeIterEnv(
          *this, envDesc ? envDesc->envReg : kInvalidReg);
      emitForInOfLhsStore(loop->_left, nextValReg);
      freeTemp(nextValReg);
      genStatement(loop->_body);
      leaveForInOfIterEnv(envDesc, prevScope);
    }
    leaveTry(forAwaitTry);
    emitJmpTo(getNextLabel);

    // 6. Single-body async close handler (`nextMethodReg` is dead once abrupt
    //    close begins, so exclude it from close-result await spills).
    {
      ScopedExcludeFromSpill excludeNextMethod(*this, nextMethodReg);
      emitGenLoopCloseCleanup(
          forAwaitTry,
          exitLabel,
          iterReg,
          kInvalidReg,
          /* isAsync */ true,
          needsOverloadYield);
    }
  }

  curTdzState_ = std::move(preLoopTdz);
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);

  freeTemp(nextMethodReg);
  freeTemp(iterReg);
}

} // namespace hbc
} // namespace hermes
