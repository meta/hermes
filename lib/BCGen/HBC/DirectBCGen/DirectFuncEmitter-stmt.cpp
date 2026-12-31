/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "DirectFuncEmitter.h"

#include "llvh/ADT/ScopeExit.h"

#include <algorithm>
#include <limits>

namespace hermes {
namespace hbc {

void DirectFuncEmitter::genStatement(ESTree::Node *stmt) {
  assert(stmt && "statement node must not be null");

  ScopedLocChange slc(curLoc_, stmt->getDebugLoc());
  ++statementCount_;

  switch (stmt->getKind()) {
    case ESTree::NodeKind::FunctionDeclaration:
      // Already hoisted and initialized at scope entry.
      return;
    case ESTree::NodeKind::ClassDeclaration:
      genClassDeclaration(llvh::cast<ESTree::ClassDeclarationNode>(stmt));
      return;
    case ESTree::NodeKind::EmptyStatement:
      return;
    case ESTree::NodeKind::DebuggerStatement:
      emitDebugger();
      return;
    case ESTree::NodeKind::BlockStatement:
      genBlockStatement(llvh::cast<ESTree::BlockStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ExpressionStatement:
      genExpressionStatement(llvh::cast<ESTree::ExpressionStatementNode>(stmt));
      return;
    case ESTree::NodeKind::VariableDeclaration:
      genVariableDeclaration(llvh::cast<ESTree::VariableDeclarationNode>(stmt));
      return;
    case ESTree::NodeKind::ReturnStatement:
      genReturnStatement(llvh::cast<ESTree::ReturnStatementNode>(stmt));
      return;
    case ESTree::NodeKind::IfStatement:
      genIfStatement(llvh::cast<ESTree::IfStatementNode>(stmt));
      return;
    case ESTree::NodeKind::WhileStatement:
      genWhileStatement(llvh::cast<ESTree::WhileStatementNode>(stmt));
      return;
    case ESTree::NodeKind::DoWhileStatement:
      genDoWhileStatement(llvh::cast<ESTree::DoWhileStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ForStatement:
      genForStatement(llvh::cast<ESTree::ForStatementNode>(stmt));
      return;
    case ESTree::NodeKind::WithStatement:
      genWithStatement(llvh::cast<ESTree::WithStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ForInStatement:
      genForInStatement(llvh::cast<ESTree::ForInStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ForOfStatement:
      genForOfStatement(llvh::cast<ESTree::ForOfStatementNode>(stmt));
      return;
    case ESTree::NodeKind::SwitchStatement:
      genSwitchStatement(llvh::cast<ESTree::SwitchStatementNode>(stmt));
      return;
    case ESTree::NodeKind::TryStatement:
      genTryStatement(llvh::cast<ESTree::TryStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ThrowStatement:
      genThrowStatement(llvh::cast<ESTree::ThrowStatementNode>(stmt));
      return;
    case ESTree::NodeKind::LabeledStatement:
      genLabeledStatement(llvh::cast<ESTree::LabeledStatementNode>(stmt));
      return;
    case ESTree::NodeKind::BreakStatement:
      genBreakStatement(llvh::cast<ESTree::BreakStatementNode>(stmt));
      return;
    case ESTree::NodeKind::ContinueStatement:
      genContinueStatement(llvh::cast<ESTree::ContinueStatementNode>(stmt));
      return;
    default:
      stageError(stmt->getSourceRange(), "invalid statement encountered.");
      return;
  }
}

void DirectFuncEmitter::genWithStatement(ESTree::WithStatementNode *with) {
  {
    ExprVal val = genExpr(with->_object);
    bool valIsTemp = false;
    uint32_t valReg = materializeToReg(val, valIsTemp);
    uint32_t objReg = allocTemp();
    emitBuiltinCall(objReg, BuiltinMethod::HermesBuiltin_toObject, {valReg});
    emitDeclStore(
        with->getScope()->getWithObjectDecl(), objReg, /* isDeclInit */ true);
    freeTemp(objReg);
    if (valIsTemp)
      freeTemp(valReg);
  }

  sema::LexicalScope *prevScope = curLexScope_;
  auto restoreScope = llvh::make_scope_exit([this, prevScope]() {
    curLexScope_ = prevScope;
    if (!hitWideModeLimit_)
      recordScopeTransitionDebugLoc();
  });
  curLexScope_ = with->getScope();
  recordScopeTransitionDebugLoc();
  genStatement(with->_body);
}

void DirectFuncEmitter::genBlockStatement(ESTree::BlockStatementNode *block) {
  sema::LexicalScope *prevScope = curLexScope_;
  auto restoreScope = llvh::make_scope_exit([this, prevScope]() {
    curLexScope_ = prevScope;
    if (!hitWideModeLimit_)
      recordScopeTransitionDebugLoc();
  });
  if (sema::LexicalScope *scope = block->getScope()) {
    curLexScope_ = scope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(scope);
  }
  for (ESTree::Node &stmt : block->_body) {
    genStatement(&stmt);
    if (hitWideModeLimit_)
      return;
  }
}

void DirectFuncEmitter::genVariableDeclaration(
    ESTree::VariableDeclarationNode *vd) {
  for (ESTree::Node &node : vd->_declarations) {
    auto *declNode = llvh::cast<ESTree::VariableDeclaratorNode>(&node);
    ScopedLocChange slc(curLoc_, declNode->getDebugLoc());
    ++statementCount_;

    if (auto *idNode = llvh::dyn_cast<ESTree::IdentifierNode>(declNode->_id)) {
      const sema::Decl *decl = resolveIdentDecl(idNode);
      assert(decl && "VariableDeclarator identifier must have resolved Decl");

      if (!declNode->_init) {
        // Under TDZ, `let x;` transitions the binding from Empty/Uninit to
        // undefined/DefInit at the declaration site. An uninitialized `var x;`
        // is a runtime no-op and must not overwrite a TDZ-bearing parameter or
        // hoisted function sharing the same Decl.
        if (vd->_kind != kw_.identVar && declObeysTDZ(decl)) {
          auto it = declStorage_.find(decl);
          if (it != declStorage_.end() &&
              it->second.kind == DeclStorage::Kind::LocalReg) {
            emitLoadConstUndefined(it->second.index);
            curTdzState_[packPhysicalBindingID(it->second)] = TdzState::DefInit;
            recordTdzAtPossibleThrow();
          } else {
            uint32_t undefReg = allocTemp();
            emitLoadConstUndefined(undefReg);
            emitDeclStore(decl, undefReg, /* isDeclInit */ true);
            freeTemp(undefReg);
          }
        }
        continue;
      }

      Identifier nameHint = Identifier::getFromPointer(idNode->_name);

      // The initializer of a `var` is assigned to the object of a `with`.
      if (LLVM_UNLIKELY(idNode->isBehindWith())) {
        DirectLRef lref = createLRef(idNode, LocalMutationSet{});
        ExprVal initVal = genExpr(declNode->_init, kNoReg, nameHint);
        bool initIsTemp = false;
        uint32_t initReg = materializeToReg(initVal, initIsTemp);
        storeLRef(lref, initReg, /* isDeclInit */ true);
        if (initIsTemp)
          freeTemp(initReg);
        releaseLRef(lref);
        continue;
      }

      // Destination-driven fast path for uncaptured local registers.
      auto it = declStorage_.find(decl);
      if (it != declStorage_.end() &&
          it->second.kind == DeclStorage::Kind::LocalReg) {
        uint32_t localReg = it->second.index;
        ExprVal initVal = genExpr(declNode->_init, localReg, nameHint);
        if (initVal.kind != ExprVal::Kind::Reg || initVal.reg != localReg) {
          emitMaterializeInto(initVal, localReg);
          releaseVal(initVal);
        }
        if (declObeysTDZ(decl)) {
          curTdzState_[packPhysicalBindingID(it->second)] = TdzState::DefInit;
          recordTdzAtPossibleThrow();
        }
        continue;
      }

      ExprVal initVal = genExpr(declNode->_init, kNoReg, nameHint);
      bool initIsTemp = false;
      uint32_t initReg = materializeToReg(initVal, initIsTemp);
      emitDeclStore(decl, initReg, /* isDeclInit */ true);
      if (initIsTemp)
        freeTemp(initReg);
      continue;
    }

    // Destructuring declarator (`let [a, b] = ...` / `const {x} = ...`).
    assert(declNode->_init && "destructuring declarator must have initializer");
    ExprVal initVal = genExpr(declNode->_init);
    if (initVal.isMutableLocal()) {
      initVal = copyToTemp(initVal);
    }
    bool initIsTemp = false;
    uint32_t initReg = materializeToReg(initVal, initIsTemp);
    emitDestructuringStore(declNode->_id, initReg, /* isDeclInit */ true);
    if (initIsTemp)
      freeTemp(initReg);
  }
}

void DirectFuncEmitter::genExpressionStatement(
    ESTree::ExpressionStatementNode *es) {
  if (globalReturnReg_ != kInvalidReg) {
    // Directive prologues (`"use strict"`, `"show source"`, etc.) still update
    // globalReturnReg_ just like ESTreeIRGen::genExpressionWrapper.
    ExprVal res = genExpr(es->_expression, globalReturnReg_);
    if (res.kind != ExprVal::Kind::Reg || res.reg != globalReturnReg_) {
      emitMaterializeInto(res, globalReturnReg_);
      releaseVal(res);
    }
    return;
  }
  genExprVoid(es->_expression);
}

void DirectFuncEmitter::genReturnStatement(ESTree::ReturnStatementNode *ret) {
  const bool isClassCtor =
      semInfo_->constructorKind != sema::FunctionInfo::ConstructorKind::None;
  const bool isReturningThis = isClassCtor && ret->_argument &&
      llvh::isa<ESTree::ThisExpressionNode>(ret->_argument);
  bool isUndefinedConst = !ret->_argument;

  uint32_t resReg = kInvalidReg;
  bool resIsTemp = false;

  if (!ret->_argument) {
    if (!isClassCtor) {
      resReg = getConstReg(ExprVal::makeUndefined(), resIsTemp);
    }
  } else {
    ExprVal res = genExpr(ret->_argument);
    if (res.kind == ExprVal::Kind::Const &&
        res.constKind == ExprVal::ConstKind::Undefined) {
      isUndefinedConst = true;
    }
    if (!isClassCtor || !isUndefinedConst) {
      // Snapshot mutable local into a temp before running any `finally` block
      // so `try { return x; } finally { x = 2; }` returns the original value of
      // `x` (and constructor return checks run after `finally`).
      if (surroundingTry_ && res.isMutableLocal()) {
        res = copyToTemp(res);
      }
      resReg = materializeToReg(res, resIsTemp);
    } else {
      releaseVal(res);
    }
  }

  if (isGeneratorInner()) {
    emitGenReturn(resReg);
    if (resIsTemp)
      freeTemp(resReg);
    return;
  }

  emitUnwindAndTransfer(
      /* targetTry */ nullptr,
      ControlFlowChange::Break,
      /* continueTarget */ nullptr,
      [this, isClassCtor, resReg, isUndefinedConst, isReturningThis]() {
        if (isClassCtor) {
          emitConstructorReturn(resReg, isUndefinedConst, isReturningThis);
        } else {
          emitRet(resReg);
        }
      });

  if (resIsTemp)
    freeTemp(resReg);
}

void DirectFuncEmitter::genIfStatement(ESTree::IfStatementNode *ifStmt) {
  ExprVal condConst;
  const bool hasConstCond = tryEvalConstExpr(ifStmt->_test, condConst);
  const bool constTruthy = hasConstCond && isConstTruthy(condConst);
  const bool prevDeadBranch = inDeadBranch_;

  if (ifStmt->_alternate) {
    DirectLabel thenLabel;
    DirectLabel elseLabel;
    DirectLabel endLabel;
    genCondBranch(
        ifStmt->_test, thenLabel, elseLabel, /* fallthroughTrue */ true);

    TdzStateMap preIfTdz = curTdzState_;

    bindLabel(thenLabel);
    inDeadBranch_ = prevDeadBranch || (hasConstCond && !constTruthy);
    genStatement(ifStmt->_consequent);
    bool thenTerminated = blockTerminated_;
    TdzStateMap thenTdz = curTdzState_;
    if (!thenTerminated) {
      emitJmpTo(endLabel);
    }

    curTdzState_ = std::move(preIfTdz);
    bindLabel(elseLabel);
    inDeadBranch_ = prevDeadBranch || (hasConstCond && constTruthy);
    genStatement(ifStmt->_alternate);
    inDeadBranch_ = prevDeadBranch;
    bool elseTerminated = blockTerminated_;

    if (thenTerminated && !elseTerminated) {
      // Keep else branch TDZ state.
    } else if (!thenTerminated && elseTerminated) {
      curTdzState_ = std::move(thenTdz);
    } else {
      joinTdzState(curTdzState_, thenTdz);
    }
    if (!thenTerminated || !elseTerminated) {
      bindLabel(endLabel);
    }
    blockTerminated_ = thenTerminated && elseTerminated;
    return;
  }

  DirectLabel thenLabel;
  DirectLabel endLabel;
  genCondBranch(ifStmt->_test, thenLabel, endLabel, /* fallthroughTrue */ true);

  TdzStateMap preIfTdz = curTdzState_;

  bindLabel(thenLabel);
  inDeadBranch_ = prevDeadBranch || (hasConstCond && !constTruthy);
  genStatement(ifStmt->_consequent);
  inDeadBranch_ = prevDeadBranch;
  if (blockTerminated_) {
    curTdzState_ = std::move(preIfTdz);
  } else {
    joinTdzState(curTdzState_, preIfTdz);
  }
  bindLabel(endLabel);
}

void DirectFuncEmitter::genWhileLoopBody(
    sema::LexicalScope *scope,
    ESTree::Node *body) {
  if (!scope) {
    genStatement(body);
    return;
  }
  // The scope has no declarations. It is only for the debugger.
  sema::LexicalScope *prevScope = curLexScope_;
  curLexScope_ = scope;
  recordScopeTransitionDebugLoc();
  emitScopeDeclarations(scope);
  genStatement(body);
  curLexScope_ = prevScope;
  if (!hitWideModeLimit_)
    recordScopeTransitionDebugLoc();
}

void DirectFuncEmitter::genWhileStatement(ESTree::WhileStatementNode *loop) {
  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &testLabel);

  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    auto envIt = loopEnvInfo_.find(loop);
    const LoopEnvInfo *envDesc =
        (envIt != loopEnvInfo_.end() &&
         (envIt->second.kind == LoopEnvKind::WhileBodyEnv ||
          envIt->second.kind == LoopEnvKind::WhileTestEnv))
        ? &envIt->second
        : nullptr;
    const LoopEnvInfo *envRegs = envDesc;
    const bool envBeforeTest =
        envDesc && envDesc->kind == LoopEnvKind::WhileTestEnv;

    bindLabel(testLabel);
    if (envBeforeTest) {
      emitCreateInnerLoopEnv(envRegs->envReg, envDesc->iterEnvSize);
      pushActiveEnv(
          envDesc->iterEnvDepth, envRegs->envReg, envDesc->iterScopeID);
    }
    ScopedActiveFixedReg activeTestEnv(
        *this, envBeforeTest ? envRegs->envReg : kInvalidReg);
    genCondBranch(
        loop->_test, bodyLabel, exitLabel, /* fallthroughTrue */ true);

    bindLabel(bodyLabel);
    if (envDesc && !envBeforeTest) {
      emitCreateInnerLoopEnv(envRegs->envReg, envDesc->iterEnvSize);
      pushActiveEnv(
          envDesc->iterEnvDepth, envRegs->envReg, envDesc->iterScopeID);
    }
    ScopedActiveFixedReg activeBodyEnv(
        *this, (envDesc && !envBeforeTest) ? envRegs->envReg : kInvalidReg);

    genWhileLoopBody(loop->getScope(), loop->_body);

    if (envDesc) {
      popActiveEnv();
    }
    emitJmpTo(testLabel);
  }

  curTdzState_ = std::move(preLoopTdz);
  bindLabel(exitLabel);
}

void DirectFuncEmitter::genDoWhileStatement(
    ESTree::DoWhileStatementNode *loop) {
  DirectLabel bodyLabel;
  DirectLabel testLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &testLabel);

  degradeUninitToMaybeInit(curTdzState_);

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    auto envIt = loopEnvInfo_.find(loop);
    const LoopEnvInfo *envDesc =
        (envIt != loopEnvInfo_.end() &&
         (envIt->second.kind == LoopEnvKind::WhileBodyEnv ||
          envIt->second.kind == LoopEnvKind::WhileTestEnv))
        ? &envIt->second
        : nullptr;
    const LoopEnvInfo *envRegs = envDesc;
    ScopedActiveFixedReg activeLoopEnv(
        *this, envRegs ? envRegs->envReg : kInvalidReg);
    const bool envCoversTest =
        envDesc && envDesc->kind == LoopEnvKind::WhileTestEnv;

    bindLabel(bodyLabel);
    if (envDesc) {
      emitCreateInnerLoopEnv(envRegs->envReg, envDesc->iterEnvSize);
      pushActiveEnv(
          envDesc->iterEnvDepth, envRegs->envReg, envDesc->iterScopeID);
    }

    genWhileLoopBody(loop->getScope(), loop->_body);

    if (envDesc && !envCoversTest) {
      popActiveEnv();
    }

    bindLabel(testLabel);
    genCondBranch(
        loop->_test, bodyLabel, exitLabel, /* fallthroughTrue */ false);

    if (envCoversTest) {
      popActiveEnv();
    }
  }
  bindLabel(exitLabel);
}

void DirectFuncEmitter::genScopedForStatement(
    ESTree::ForStatementNode *loop,
    const LoopEnvInfo &desc) {
  const LoopEnvInfo &regs = desc;
  DirectLabel loopLabel;
  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel updateLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &updateLabel);

  degradeUninitToMaybeInit(curTdzState_);

  // 1. Allocate initEnv and run loop->_init inside it (only envReg is written
  //    during init; scopedFirstReg and scopedCarryRegs are populated right
  //    after init so a yield in init never spills unwritten registers!).
  emitCreateInnerLoopEnv(regs.envReg, desc.iterEnvSize);
  ScopedActiveFixedReg activeIterEnv(*this, regs.envReg);
  pushActiveEnv(desc.iterEnvDepth, regs.envReg, desc.iterScopeID);

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();
  if (loopScope) {
    curLexScope_ = loopScope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(loopScope);
  }

  if (loop->_init) {
    if (llvh::isa<ESTree::VariableDeclarationNode>(loop->_init)) {
      genStatement(loop->_init);
    } else {
      genExprVoid(loop->_init);
    }
  }
  const uint32_t headerStmt = statementCount_;

  // Save initialized header bindings into loop-carried temp registers.
  // Neither scopedFirstReg nor scopedCarryRegs are live across any user code
  // that can suspend (they are read immediately at loopLabel before update/test
  // and overwritten right at updateLabel before jumping to loopLabel), so they
  // are intentionally NOT registered in activeFixedRegs_ (avoids Theta(K*Y)
  // dead spills across body yields).
  for (size_t i = 0; i < desc.scopedCarryDecls.size(); ++i) {
    const DeclStorage &st = declStorage_[desc.scopedCarryDecls[i]];
    assert(st.kind == DeclStorage::Kind::EnvSlot);
    emitLoadFromEnv(regs.scopedCarryRegs[i], regs.envReg, st.index);
  }
  emitLoadConstTrue(regs.scopedFirstReg);
  curLexScope_ = prevScope;
  popActiveEnv();

  // 2. Per-iteration loop header: allocate sibling iterEnv under enclosing env.
  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    SMLoc headerLoc = loop->_update ? loop->_update->getDebugLoc()
        : loop->_test               ? loop->_test->getDebugLoc()
                                    : loop->getDebugLoc();
    {
      ScopedLocChange headerSlc(curLoc_, headerLoc);
      statementCount_ = 0;
      bindLabel(loopLabel);
      emitCreateInnerLoopEnv(regs.envReg, desc.iterEnvSize);
      if (loopScope) {
        curLexScope_ = loopScope;
      }
      pushActiveEnv(desc.iterEnvDepth, regs.envReg, desc.iterScopeID);

      // Copy loop-carried values into fresh iterEnv and mark DefInit for TDZ.
      for (size_t i = 0; i < desc.scopedCarryDecls.size(); ++i) {
        const sema::Decl *decl = desc.scopedCarryDecls[i];
        const DeclStorage &st = declStorage_[decl];
        emitStoreToEnv(regs.envReg, st.index, regs.scopedCarryRegs[i]);
        if (declObeysTDZ(decl)) {
          curTdzState_[packPhysicalBindingID(st)] = TdzState::DefInit;
        }
      }

      statementCount_ = headerStmt;

      // Run `update` inside the new iteration's environment on all iterations
      // after the first (matching ES6 CreatePerIterationEnvironment +
      // ESTreeIRGen).
      emitCondJmp1(JmpTrueOp, JmpTrueLongOp, testLabel, regs.scopedFirstReg);
      if (loop->_update) {
        ScopedLocChange updSlc(curLoc_, loop->_update->getDebugLoc());
        genExprVoid(loop->_update);
      }

      {
        ScopedLocChange testSlc(
            curLoc_,
            loop->_test ? loop->_test->getDebugLoc() : loop->getDebugLoc());
        bindLabel(testLabel);
        if (loop->_test) {
          genCondBranch(
              loop->_test, bodyLabel, exitLabel, /* fallthroughTrue */ true);
        }
      }
    }

    bindLabel(bodyLabel);
    genStatement(loop->_body);

    // `continue` target: copy updated bindings out to carryRegs and clear
    // `first`.
    bindLabel(updateLabel);
    for (size_t i = 0; i < desc.scopedCarryDecls.size(); ++i) {
      const DeclStorage &st = declStorage_[desc.scopedCarryDecls[i]];
      emitLoadFromEnv(regs.scopedCarryRegs[i], regs.envReg, st.index);
    }
    emitLoadConstFalse(regs.scopedFirstReg);
    emitJmpTo(loopLabel);

    curLexScope_ = prevScope;
    popActiveEnv();
  }
  bindLabel(exitLabel);
}

void DirectFuncEmitter::genForStatement(ESTree::ForStatementNode *loop) {
  auto envIt = loopEnvInfo_.find(loop);
  if (envIt != loopEnvInfo_.end() &&
      envIt->second.kind == LoopEnvKind::ForScopedEnv) {
    genScopedForStatement(loop, envIt->second);
    return;
  }

  const LoopEnvInfo *bodyEnv = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForBodyEnv)
      ? &envIt->second
      : nullptr;
  const LoopEnvInfo *bodyRegs = bodyEnv;
  const bool hasOuterHeaderEnv =
      (bodyEnv && bodyEnv->outerScopeID != kInvalidDirectScopeID);

  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel updateLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &updateLabel);

  sema::LexicalScope *prevScope = curLexScope_;
  if (hasOuterHeaderEnv) {
    emitCreateInnerLoopEnv(bodyRegs->outerEnvReg, bodyEnv->outerEnvSize);
    pushActiveEnv(
        bodyEnv->outerEnvDepth, bodyRegs->outerEnvReg, bodyEnv->outerScopeID);
  }
  ScopedActiveFixedReg activeOuterEnv(
      *this, hasOuterHeaderEnv ? bodyRegs->outerEnvReg : kInvalidReg);
  if (sema::LexicalScope *scope = loop->getScope()) {
    curLexScope_ = scope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(scope);
  }

  if (loop->_init) {
    if (llvh::isa<ESTree::VariableDeclarationNode>(loop->_init)) {
      genStatement(loop->_init);
    } else {
      genExprVoid(loop->_init);
    }
  }
  // Carry `init`'s final statementCount_ directly into `test` and `update` so
  // `init` -> first `test` has zero extra stop and `update` -> `test` shares a
  // single header statement ID distinct from `body`
  // (test/debugger/step-for.js).
  const uint32_t headerStmt = statementCount_;

  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    {
      ScopedLocChange testSlc(
          curLoc_,
          loop->_test ? loop->_test->getDebugLoc() : loop->getDebugLoc());
      statementCount_ = headerStmt;
      bindLabel(testLabel);
      if (loop->_test) {
        genCondBranch(
            loop->_test, bodyLabel, exitLabel, /* fallthroughTrue */ true);
      }
    }

    bindLabel(bodyLabel);
    uint32_t postBodyStmt = 0;
    {
      if (bodyEnv) {
        if (hasOuterHeaderEnv) {
          emitCreateSiblingLoopEnv(bodyRegs->envReg, bodyEnv->iterEnvSize);
          uint32_t copyTmp = allocTemp();
          for (size_t i = 0; i < bodyEnv->forVarCopies.size(); ++i) {
            const LoopEnvInfo::ForVarCopy &vc = bodyEnv->forVarCopies[i];
            const DeclStorage &outerSt = bodyRegs->forVarOuterStorage[i];
            assert(outerSt.kind == DeclStorage::Kind::EnvSlot);
            assert(vc.innerStorage.kind == DeclStorage::Kind::EnvSlot);
            emitLoadFromEnv(copyTmp, bodyRegs->outerEnvReg, outerSt.index);
            emitStoreToEnv(bodyRegs->envReg, vc.innerStorage.index, copyTmp);
            declStorage_[vc.decl] = vc.innerStorage;
            if (declObeysTDZ(vc.decl)) {
              curTdzState_[packPhysicalBindingID(vc.innerStorage)] =
                  TdzState::DefInit;
            }
          }
          freeTemp(copyTmp);
          replaceTopActiveEnv(
              bodyEnv->iterEnvDepth, bodyRegs->envReg, bodyEnv->iterScopeID);
        } else {
          emitCreateInnerLoopEnv(bodyRegs->envReg, bodyEnv->iterEnvSize);
          pushActiveEnv(
              bodyEnv->iterEnvDepth, bodyRegs->envReg, bodyEnv->iterScopeID);
          for (size_t i = 0; i < bodyEnv->forVarCopies.size(); ++i) {
            const LoopEnvInfo::ForVarCopy &vc = bodyEnv->forVarCopies[i];
            const DeclStorage &outerSt = bodyRegs->forVarOuterStorage[i];
            assert(outerSt.kind == DeclStorage::Kind::LocalReg);
            assert(vc.innerStorage.kind == DeclStorage::Kind::EnvSlot);
            emitStoreToEnv(
                bodyRegs->envReg, vc.innerStorage.index, outerSt.index);
            declStorage_[vc.decl] = vc.innerStorage;
            if (declObeysTDZ(vc.decl)) {
              curTdzState_[packPhysicalBindingID(vc.innerStorage)] =
                  TdzState::DefInit;
            }
          }
        }
      }
      // Register bodyRegs->envReg ONLY while it is initialized (inside body,
      // not during init/test before CreateEnvironment or during update after
      // copyback!).
      ScopedActiveFixedReg activeBodyEnv(
          *this, bodyRegs ? bodyRegs->envReg : kInvalidReg);
      genStatement(loop->_body);
      postBodyStmt = statementCount_;
    }

    // `continue` target: copy inner env bindings back to outer loop-carried
    // storage before running `update` with shared `headerStmt`.
    SMLoc updateLoc = loop->_update ? loop->_update->getDebugLoc()
        : loop->_test               ? loop->_test->getDebugLoc()
                                    : loop->getDebugLoc();
    {
      ScopedLocChange updSlc(curLoc_, updateLoc);
      statementCount_ = headerStmt;
      bindLabel(updateLabel);
      if (bodyEnv) {
        if (hasOuterHeaderEnv) {
          uint32_t copyTmp = allocTemp();
          for (size_t i = 0; i < bodyEnv->forVarCopies.size(); ++i) {
            const LoopEnvInfo::ForVarCopy &vc = bodyEnv->forVarCopies[i];
            const DeclStorage &outerSt = bodyRegs->forVarOuterStorage[i];
            emitLoadFromEnv(copyTmp, bodyRegs->envReg, vc.innerStorage.index);
            emitStoreToEnv(bodyRegs->outerEnvReg, outerSt.index, copyTmp);
            declStorage_[vc.decl] = outerSt;
          }
          freeTemp(copyTmp);
          replaceTopActiveEnv(
              bodyEnv->outerEnvDepth,
              bodyRegs->outerEnvReg,
              bodyEnv->outerScopeID);
        } else {
          for (size_t i = 0; i < bodyEnv->forVarCopies.size(); ++i) {
            const LoopEnvInfo::ForVarCopy &vc = bodyEnv->forVarCopies[i];
            const DeclStorage &outerSt = bodyRegs->forVarOuterStorage[i];
            emitLoadFromEnv(
                outerSt.index, bodyRegs->envReg, vc.innerStorage.index);
            declStorage_[vc.decl] = outerSt;
          }
          popActiveEnv();
        }
      }

      if (loop->_update) {
        genExprVoid(loop->_update);
      }
      emitJmpTo(testLabel);
    }
    statementCount_ = postBodyStmt;
  }

  curTdzState_ = std::move(preLoopTdz);
  if (hasOuterHeaderEnv) {
    popActiveEnv();
  }
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);
}

void DirectFuncEmitter::genForInStatement(ESTree::ForInStatementNode *loop) {
  auto envIt = loopEnvInfo_.find(loop);
  const LoopEnvInfo *envDesc = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForInOfEnv)
      ? &envIt->second
      : nullptr;
  const LoopEnvInfo *envRegs = envDesc;
  ScopedActiveFixedReg activeLoopEnv(
      *this, envRegs ? envRegs->envReg : kInvalidReg);

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();

  // 1. Allocate head TDZ initialization env BEFORE evaluating `rhs` so any
  //    closure or reference in `rhs` sees the uninitialized loop-head bindings.
  if (envDesc) {
    emitCreateInnerLoopEnv(envRegs->envReg, envDesc->iterEnvSize);
    pushActiveEnv(envDesc->iterEnvDepth, envRegs->envReg, envDesc->iterScopeID);
  }
  if (loopScope) {
    curLexScope_ = loopScope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(loopScope);
  }

  // Legacy Annex B `for (var i = init in rhs)` initializer.
  if (auto *vd = llvh::dyn_cast<ESTree::VariableDeclarationNode>(loop->_left)) {
    assert(vd->_declarations.size() == 1 && "for-in must have one declarator");
    auto *declarator =
        llvh::cast<ESTree::VariableDeclaratorNode>(&vd->_declarations.front());
    if (declarator->_init) {
      // Sema accepts an initializer only for an identifier.
      auto *id = llvh::cast<ESTree::IdentifierNode>(declarator->_id);
      DirectLRef lref = createLRef(id, LocalMutationSet{});
      ExprVal initVal = genExpr(
          declarator->_init, kNoReg, Identifier::getFromPointer(id->_name));
      bool initIsTemp = false;
      uint32_t initReg = materializeToReg(initVal, initIsTemp);
      storeLRef(lref, initReg, /* isDeclInit */ true);
      if (initIsTemp)
        freeTemp(initReg);
      releaseLRef(lref);
    }
  }

  // 2. Evaluate `rhs` into a fresh loop-owned `base` temp (GetPNameList boxes
  //    primitive bases in place).
  uint32_t baseReg = allocTemp();
  {
    ScopedExcludeFromSpill excludeBase(*this, baseReg);
    ExprVal rhsVal = genExpr(loop->_right);
    emitMaterializeInto(rhsVal, baseReg);
    releaseVal(rhsVal);
  }
  if (envDesc) {
    curLexScope_ = prevScope;
    popActiveEnv();
  }

  // 3. Pre-initialize `idx` and `size` and run GetPNameList.
  uint32_t iterReg = allocTemp();
  uint32_t idxReg = allocTemp();
  uint32_t sizeReg = allocTemp();
  emitLoadConstZero(idxReg);
  emitLoadConstZero(sizeReg);

  DirectLabel getNextLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &getNextLabel);

  emitGetPNameList(iterReg, baseReg, idxReg, sizeReg);
  emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, exitLabel, iterReg);

  // 4. Loop body with fresh sibling per-iteration env BEFORE evaluating `lhs`.
  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    bindLabel(getNextLabel);
    uint32_t propReg = allocTemp();
    emitGetNextPName(propReg, iterReg, baseReg, idxReg, sizeReg);
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, exitLabel, propReg);

    enterForInOfIterEnv(envDesc, loopScope, /* emitDecls */ true);
    emitForInOfLhsStore(loop->_left, propReg);
    freeTemp(propReg);

    genStatement(loop->_body);

    leaveForInOfIterEnv(envDesc, prevScope);
    emitJmpTo(getNextLabel);
  }

  curTdzState_ = std::move(preLoopTdz);
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);

  freeTemp(sizeReg);
  freeTemp(idxReg);
  freeTemp(iterReg);
  freeTemp(baseReg);
}

void DirectFuncEmitter::genForOfStatement(ESTree::ForOfStatementNode *loop) {
  if (loop->_await) {
    genAsyncForOfStatement(loop);
    return;
  }

  auto envIt = loopEnvInfo_.find(loop);
  const LoopEnvInfo *envDesc = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForInOfEnv)
      ? &envIt->second
      : nullptr;
  const LoopEnvInfo *envRegs = envDesc;
  ScopedActiveFixedReg activeLoopEnv(
      *this, envRegs ? envRegs->envReg : kInvalidReg);

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();

  // 1. Allocate head TDZ initialization env BEFORE evaluating `rhs`.
  if (envDesc) {
    emitCreateInnerLoopEnv(envRegs->envReg, envDesc->iterEnvSize);
    pushActiveEnv(envDesc->iterEnvDepth, envRegs->envReg, envDesc->iterScopeID);
  }
  if (loopScope) {
    curLexScope_ = loopScope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(loopScope);
  }

  // 2. Evaluate `rhs` into fresh loop-owned `srcOrNext` temp.
  uint32_t srcOrNextReg = allocTemp();
  {
    ScopedExcludeFromSpill excludeSrc(*this, srcOrNextReg);
    ExprVal rhsVal = genExpr(loop->_right);
    emitMaterializeInto(rhsVal, srcOrNextReg);
    releaseVal(rhsVal);
  }
  if (envDesc) {
    curLexScope_ = prevScope;
    popActiveEnv();
  }

  // 3. IteratorBegin OUTSIDE this loop's own close handler.
  uint32_t iterReg = allocTemp();
  emitIteratorBegin(iterReg, srcOrNextReg);

  DirectLabel getNextLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(
      *this, loop, &exitLabel, &getNextLabel, /* isClosingLoop */ true);

  // 4. IteratorNext OUTSIDE this loop's own close handler.
  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    bindLabel(getNextLabel);
    uint32_t nextValReg = allocTemp();
    emitIteratorNext(nextValReg, iterReg, srcOrNextReg);
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, exitLabel, iterReg);

    // 5. Protected binding + body INSIDE this loop's SurroundingTry.
    SurroundingTry forOfTry{};
    DirectLabel finBodyLabel;
    DirectLabel genReturnLabel;
    if (isGeneratorInner()) {
      enterGenCleanupTry(forOfTry, loop, finBodyLabel, genReturnLabel);
    } else {
      enterTry(
          forOfTry,
          [this, iterReg, srcOrNextReg, &getNextLabel](
              ControlFlowChange cfc, DirectLabel *continueTarget) {
            // `continue` targeting THIS `for-of` loop leaves the iterator OPEN;
            // `break`, `return`, or `continue` targeting an outer loop closes
            // it.
            if (cfc == ControlFlowChange::Break ||
                continueTarget != &getNextLabel) {
              emitIteratorClose(
                  iterReg, srcOrNextReg, /* ignoreInnerException */ false);
            }
          });
    }

    enterForInOfIterEnv(envDesc, loopScope, /* emitDecls */ true);
    emitForInOfLhsStore(loop->_left, nextValReg);
    freeTemp(nextValReg);

    genStatement(loop->_body);

    leaveForInOfIterEnv(envDesc, prevScope);
    leaveTry(forOfTry);
    emitJmpTo(getNextLabel);

    if (isGeneratorInner()) {
      emitGenLoopCloseCleanup(
          forOfTry,
          exitLabel,
          iterReg,
          srcOrNextReg,
          /* isAsync */ false,
          /* needsOverloadYield */ false);
    } else {
      bindLabel(forOfTry.catchLabel);
      uint32_t exReg = allocTemp();
      emitCatch(exReg);
      emitIteratorClose(iterReg, srcOrNextReg, /* ignoreInnerException */ true);
      emitThrow(exReg);
      freeTemp(exReg);

      finalizeTryHandlers(forOfTry);
    }
  }

  curTdzState_ = std::move(preLoopTdz);
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);

  freeTemp(iterReg);
  freeTemp(srcOrNextReg);
}

void DirectFuncEmitter::genSwitchStatement(ESTree::SwitchStatementNode *sw) {
  sema::LexicalScope *prevScope = curLexScope_;
  auto restoreScope =
      llvh::make_scope_exit([this, prevScope]() { curLexScope_ = prevScope; });

  llvh::SmallVector<ESTree::SwitchCaseNode *, 8> caseNodes;
  for (ESTree::Node &c : sw->_cases) {
    caseNodes.push_back(llvh::cast<ESTree::SwitchCaseNode>(&c));
  }

  const size_t numCases = caseNodes.size();
  constexpr size_t kNoDefault = static_cast<size_t>(-1);
  size_t defaultIdx = kNoDefault;

  // Analyze whether all non-default case tests are constant uint32 or string
  // literals, deduplicating duplicate keys keeping the FIRST matching case.
  bool allUInt32 = (numCases > 0);
  bool allString = (numCases > 0);
  uint32_t minUInt = std::numeric_limits<uint32_t>::max();
  uint32_t maxUInt = 0;
  llvh::DenseMap<uint64_t, size_t> seenUInts;
  llvh::DenseMap<UniqueString *, size_t> seenStrs;
  llvh::SmallVector<std::pair<UniqueString *, size_t>, 16> uniqueStrOrder;

  for (size_t i = 0; i < numCases; ++i) {
    ESTree::SwitchCaseNode *cs = caseNodes[i];
    if (!cs->_test) {
      defaultIdx = i;
      continue;
    }

    if (!allUInt32 && !allString)
      continue;

    ExprVal cv;
    if (!tryEvalConstExpr(cs->_test, cv)) {
      allUInt32 = false;
      allString = false;
      continue;
    }

    if (allUInt32) {
      if (cv.constKind == ExprVal::ConstKind::Number && cv.numVal >= 0.0 &&
          cv.numVal <= static_cast<double>(UINT32_MAX)) {
        // Key by uint32_t widened to uint64_t so -0.0 and +0.0 both map to 0
        // per JS `===` and 0xFFFFFFFF / 0xFFFFFFFE never collide with DenseMap
        // sentinels.
        uint32_t uval = static_cast<uint32_t>(cv.numVal);
        if (static_cast<double>(uval) == cv.numVal) {
          seenUInts.try_emplace(static_cast<uint64_t>(uval), i);
          minUInt = std::min(minUInt, uval);
          maxUInt = std::max(maxUInt, uval);
        } else {
          allUInt32 = false;
        }
      } else {
        allUInt32 = false;
      }
    }

    if (allString) {
      if (cv.constKind == ExprVal::ConstKind::String) {
        if (seenStrs.try_emplace(cv.strVal, i).second) {
          uniqueStrOrder.emplace_back(cv.strVal, i);
        }
      } else {
        allString = false;
      }
    }
  }

  bool useUIntSwitch = false;
  if (allUInt32 && seenUInts.size() >= 10) {
    uint32_t range = maxUInt - minUInt;
    if (range > 0 && range != UINT32_MAX &&
        (range / static_cast<uint32_t>(seenUInts.size())) <= 5) {
      useUIntSwitch = true;
    }
  }
  const bool useStringSwitch =
      !useUIntSwitch && allString && uniqueStrOrder.size() >= 10;

  // Allocate labels upfront so pointers/references into caseLabels stay valid.
  std::vector<DirectLabel> caseLabels(numCases);
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, sw, &exitLabel, nullptr);

  // Evaluate discriminant BEFORE entering the switch lexical scope and
  // instantiating case declarations (ES2023 §14.12.4,
  // SemanticResolver.cpp:545). Snapshot any mutable local into an owned temp
  // when the switch has its own scope (a promoted function declaration can
  // overwrite a var) or uses a comparison chain (`switch (x) { case (x = 2):
  // ... }`).
  ExprVal discrVal = genExpr(sw->_discriminant);
  if (discrVal.isMutableLocal() &&
      (sw->getScope() || (!useUIntSwitch && !useStringSwitch))) {
    discrVal = copyToTemp(discrVal);
  }
  bool discrIsTemp = false;
  uint32_t discrReg = materializeToReg(discrVal, discrIsTemp);

  if (sema::LexicalScope *scope = sw->getScope()) {
    curLexScope_ = scope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(scope);
  }

  uint32_t switchInstOff = 0;
  if (useUIntSwitch) {
    switchInstOff = emitUIntSwitchImm(discrReg, 0, 0, minUInt, maxUInt);
    if (discrIsTemp)
      freeTemp(discrReg);
  } else if (useStringSwitch) {
    // Placeholder swIdx = 0; finalizeBytecode allocates the real index via
    // bm.addStringSwitchImmInstr() so wide-mode retries never waste slots.
    switchInstOff = emitStringSwitchImm(
        discrReg, 0, 0, 0, static_cast<uint32_t>(uniqueStrOrder.size()));
    if (discrIsTemp)
      freeTemp(discrReg);
  } else {
    for (size_t i = 0; i < numCases; ++i) {
      if (!caseNodes[i]->_test)
        continue;
      ExprVal testVal = genExpr(caseNodes[i]->_test);
      bool testIsTemp = false;
      uint32_t testReg = materializeToReg(testVal, testIsTemp);
      emitCondJmp2(
          JStrictEqualOp, JStrictEqualLongOp, caseLabels[i], testReg, discrReg);
      if (testIsTemp)
        freeTemp(testReg);
    }
    if (discrIsTemp)
      freeTemp(discrReg);
    emitJmpTo(defaultIdx != kNoDefault ? caseLabels[defaultIdx] : exitLabel);
  }

  // Forward-jumped switch cases degrade Uninit -> MaybeInit conservatively so
  // single-pass emission emits runtime ThrowIfEmpty instead of false compile
  // errors.
  TdzStateMap switchEntryTdz = curTdzState_;
  degradeUninitToMaybeInit(switchEntryTdz);

  // Emit all case bodies in source order so fall-through works naturally (even
  // when duplicate literal case keys were deduplicated in the jump table).
  bool prevTerminated = true;
  for (size_t i = 0; i < numCases; ++i) {
    if (prevTerminated) {
      curTdzState_ = switchEntryTdz;
    } else {
      joinTdzState(curTdzState_, switchEntryTdz);
    }
    bindLabel(caseLabels[i]);
    for (ESTree::Node &stmt : caseNodes[i]->_consequent) {
      genStatement(&stmt);
      if (hitWideModeLimit_)
        return;
    }
    prevTerminated = blockTerminated_;
  }

  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);
  joinTdzState(curTdzState_, switchEntryTdz);

  if (useUIntSwitch) {
    UIntSwitchRecord rec{};
    rec.instBodyOff = switchInstOff;
    rec.defaultBodyOff = (defaultIdx != kNoDefault)
        ? caseLabels[defaultIdx].offset
        : exitLabel.offset;
    rec.minVal = minUInt;
    rec.targetBodyOffs.assign(
        static_cast<size_t>(maxUInt - minUInt) + 1, rec.defaultBodyOff);
    for (const auto &[uval, firstCaseIdx] : seenUInts) {
      rec.targetBodyOffs[static_cast<size_t>(uval - minUInt)] =
          caseLabels[firstCaseIdx].offset;
    }
    uintSwitches_.push_back(std::move(rec));
  } else if (useStringSwitch) {
    StringSwitchRecord rec{};
    rec.instBodyOff = switchInstOff;
    rec.defaultBodyOff = (defaultIdx != kNoDefault)
        ? caseLabels[defaultIdx].offset
        : exitLabel.offset;
    rec.cases.reserve(uniqueStrOrder.size());
    for (const auto &[strPtr, firstCaseIdx] : uniqueStrOrder) {
      rec.cases.emplace_back(
          modCtx_.getOrAddStringID(strPtr), caseLabels[firstCaseIdx].offset);
    }
    stringSwitches_.push_back(std::move(rec));
  }
}

void DirectFuncEmitter::genTryStatement(ESTree::TryStatementNode *tryStmt) {
  assert(
      (!tryStmt->_handler || !tryStmt->_finalizer) &&
      "SemanticResolver splits try-catch-finally into nested TryStatements");

  if (tryStmt->_handler) {
    SurroundingTry thisTry{};
    enterTry(thisTry);
    genStatement(tryStmt->_block);
    TdzStateMap normalExitTdz = curTdzState_;
    bool tryTerminated = blockTerminated_;
    leaveTry(thisTry);

    DirectLabel afterTry;
    if (!tryTerminated) {
      emitJmpTo(afterTry);
    }

    auto *cc = llvh::cast<ESTree::CatchClauseNode>(tryStmt->_handler);
    bool catchTerminated = false;
    {
      ScopedLocChange catchSlc(curLoc_, cc->getDebugLoc());
      bindLabel(thisTry.catchLabel);
      curTdzState_ = thisTry.catchTdzState;
      uint32_t exReg = allocTemp();
      emitCatch(exReg);

      sema::LexicalScope *prevScope = curLexScope_;
      if (sema::LexicalScope *scope = cc->getScope()) {
        curLexScope_ = scope;
        recordScopeTransitionDebugLoc();
        emitScopeDeclarations(scope);
      }
      if (cc->_param) {
        emitDestructuringStore(cc->_param, exReg, /* isDeclInit */ true);
      }
      freeTemp(exReg);
      genStatement(cc->_body);
      catchTerminated = blockTerminated_;
      curLexScope_ = prevScope;
      recordScopeTransitionDebugLoc();
    }

    if (tryTerminated && !catchTerminated) {
      // Keep catch branch TDZ state.
    } else if (!tryTerminated && catchTerminated) {
      curTdzState_ = std::move(normalExitTdz);
    } else {
      joinTdzState(curTdzState_, normalExitTdz);
    }

    if (!tryTerminated || !catchTerminated) {
      bindLabel(afterTry);
    }
    blockTerminated_ = tryTerminated && catchTerminated;
    finalizeTryHandlers(thisTry);
    return;
  }

  assert(tryStmt->_finalizer && "TryStatement must have handler or finalizer");
  if (isGeneratorInner()) {
    SurroundingTry thisTry{};
    DirectLabel finBodyLabel;
    DirectLabel genReturnLabel;
    DirectLabel afterTry;
    enterGenCleanupTry(thisTry, tryStmt, finBodyLabel, genReturnLabel);
    genStatement(tryStmt->_block);
    bool tryTerminated = blockTerminated_;
    leaveTry(thisTry);

    // Normal fallthrough predecessor: finKind = 0 -> finBodyLabel.
    if (!tryTerminated) {
      mergeFinEntryTdz(thisTry);
      emitStoreConstNumToGenEnv(thisTry.finKindSlot, 0.0);
      emitJmpTo(finBodyLabel);
    }

    // Emit catch/genReturn predecessors, bind single finalizer body outside
    // thisTry (inside thisTry.outer), run finalizer ONCE, and dispatch exit.
    beginCleanupBody(thisTry);
    {
      ScopedLocChange finSlc(curLoc_, tryStmt->_finalizer->getDebugLoc());
      genStatement(tryStmt->_finalizer);
    }
    TdzStateMap afterFinTdz = curTdzState_;
    bool finTerminated = blockTerminated_;
    if (!finTerminated) {
      emitCleanupExitDispatch(thisTry, afterTry);
    }
    curTdzState_ = std::move(afterFinTdz);
    if (!afterTry.patchList.empty()) {
      bindLabel(afterTry);
      blockTerminated_ = false;
    } else {
      blockTerminated_ = finTerminated;
    }
    return;
  }

  // Inside a provably unreachable constant-condition `if` arm, emit the try
  // body and finalizer ONCE instead of duplicating the finalizer across normal,
  // throw, and break/return exits (avoiding 2^N blowup and multiplied
  // diagnostics on nested dead `try/finally` while validating every AST node).
  if (inDeadBranch_) {
    TdzStateMap preTryTdz = curTdzState_;
    genStatement(tryStmt->_block);
    if (blockTerminated_) {
      curTdzState_ = std::move(preTryTdz);
      blockTerminated_ = false;
    } else {
      joinTdzState(curTdzState_, preTryTdz);
    }
    genStatement(tryStmt->_finalizer);
    return;
  }

  SurroundingTry thisTry{};
  enterTry(
      thisTry,
      [this, fin = tryStmt->_finalizer](ControlFlowChange, DirectLabel *) {
        genStatement(fin);
      });
  genStatement(tryStmt->_block);
  leaveTry(thisTry);

  // Normal exit path: run finally once outside thisTry.
  genStatement(tryStmt->_finalizer);
  TdzStateMap afterNormalFinTdz = curTdzState_;
  bool normalTerminated = blockTerminated_;

  DirectLabel afterTry;
  if (!normalTerminated) {
    emitJmpTo(afterTry);
  }

  // Exceptional exit path: catch, run finally, and rethrow.
  {
    ScopedLocChange finSlc(curLoc_, tryStmt->_finalizer->getDebugLoc());
    bindLabel(thisTry.catchLabel);
    curTdzState_ = thisTry.catchTdzState;
    uint32_t exReg = allocTemp();
    emitCatch(exReg);
    genStatement(tryStmt->_finalizer);
    emitThrow(exReg);
    freeTemp(exReg);
  }

  curTdzState_ = std::move(afterNormalFinTdz);
  if (!normalTerminated) {
    bindLabel(afterTry);
  }
  blockTerminated_ = normalTerminated;
  finalizeTryHandlers(thisTry);
}

void DirectFuncEmitter::genThrowStatement(ESTree::ThrowStatementNode *ts) {
  ExprVal val = genExpr(ts->_argument);
  bool isTemp = false;
  uint32_t reg = materializeToReg(val, isTemp);
  recordTdzAtPossibleThrow();
  emitThrow(reg);
  if (isTemp)
    freeTemp(reg);
  blockTerminated_ = true;
}

void DirectFuncEmitter::genLabeledStatement(
    ESTree::LabeledStatementNode *labeled) {
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, labeled, &exitLabel, nullptr);
  genStatement(labeled->_body);
  bindLabel(exitLabel);
}

void DirectFuncEmitter::genBreakStatement(ESTree::BreakStatementNode *brk) {
  uint32_t idx = brk->getLabelIndex();
  assert(idx < labels_.size() && "break labelIndex out of range");
  const GotoLabel &label = labels_[idx];
  assert(label.breakTarget && "breakTarget not set");

  if (isGeneratorInner()) {
    emitGenTransfer(label, /* isContinue */ false, *label.breakTarget);
    return;
  }

  emitUnwindAndTransfer(
      label.surroundingTry,
      ControlFlowChange::Break,
      /* continueTarget */ nullptr,
      [this, target = label.breakTarget]() { emitJmpTo(*target); });
}

void DirectFuncEmitter::genContinueStatement(
    ESTree::ContinueStatementNode *cont) {
  uint32_t idx = cont->getLabelIndex();
  assert(idx < labels_.size() && "continue labelIndex out of range");
  const GotoLabel &label = labels_[idx];
  assert(label.continueTarget && "continueTarget not set");

  if (isGeneratorInner()) {
    emitGenTransfer(label, /* isContinue */ true, *label.continueTarget);
    return;
  }

  emitUnwindAndTransfer(
      label.surroundingTry,
      ControlFlowChange::Continue,
      label.continueTarget,
      [this, target = label.continueTarget]() { emitJmpTo(*target); });
}

} // namespace hbc
} // namespace hermes
