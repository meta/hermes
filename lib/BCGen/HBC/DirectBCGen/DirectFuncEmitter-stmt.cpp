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
      llvm_unreachable("Unsupported statement node in DirectBCGen");
  }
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
            emitDeclStore(
                decl, undefReg, /* isDeclInit */ true, idNode->getStartLoc());
            freeTemp(undefReg);
          }
        }
        continue;
      }

      Identifier nameHint = Identifier::getFromPointer(idNode->_name);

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
      emitDeclStore(
          decl, initReg, /* isDeclInit */ true, idNode->getStartLoc());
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
  // Annex-B-safe constant-condition branch elimination.
  ExprVal cv;
  if (tryEvalConstExpr(ifStmt->_test, cv)) {
    if (isConstTruthy(cv)) {
      if (!subtreeHasFunctionDeclOrPromoted(ifStmt->_alternate)) {
        genStatement(ifStmt->_consequent);
        return;
      }
    } else {
      if (!subtreeHasFunctionDeclOrPromoted(ifStmt->_consequent)) {
        if (ifStmt->_alternate) {
          genStatement(ifStmt->_alternate);
        }
        return;
      }
    }
  }

  if (ifStmt->_alternate) {
    DirectLabel thenLabel;
    DirectLabel elseLabel;
    DirectLabel endLabel;
    genCondBranch(
        ifStmt->_test, thenLabel, elseLabel, /* fallthroughTrue */ true);

    TdzStateMap preIfTdz = curTdzState_;

    bindLabel(thenLabel);
    genStatement(ifStmt->_consequent);
    bool thenTerminated = blockTerminated_;
    TdzStateMap thenTdz = curTdzState_;
    if (!thenTerminated) {
      emitJmpTo(endLabel);
    }

    curTdzState_ = std::move(preIfTdz);
    bindLabel(elseLabel);
    genStatement(ifStmt->_alternate);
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
  genStatement(ifStmt->_consequent);
  if (blockTerminated_) {
    curTdzState_ = std::move(preIfTdz);
  } else {
    joinTdzState(curTdzState_, preIfTdz);
  }
  bindLabel(endLabel);
}

void DirectFuncEmitter::genWhileStatement(ESTree::WhileStatementNode *loop) {
  // Annex-B-safe constant-false loop elimination (`while (0) { ... }`).
  ExprVal cv;
  if (tryEvalConstExpr(loop->_test, cv) && !isConstTruthy(cv) &&
      !loop->isLabelIndexSet() &&
      !subtreeHasFunctionDeclOrPromoted(loop->_body)) {
    return;
  }

  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &testLabel);

  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    auto envIt = loopEnvInfo_.find(loop);
    const LoopEnvInfo *envInfo =
        (envIt != loopEnvInfo_.end() &&
         (envIt->second.kind == LoopEnvKind::WhileBodyEnv ||
          envIt->second.kind == LoopEnvKind::WhileTestEnv))
        ? &envIt->second
        : nullptr;
    const bool envBeforeTest =
        envInfo && envInfo->kind == LoopEnvKind::WhileTestEnv;

    bindLabel(testLabel);
    if (envBeforeTest) {
      emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
      pushActiveEnv(
          envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
    }
    genCondBranch(
        loop->_test, bodyLabel, exitLabel, /* fallthroughTrue */ true);

    bindLabel(bodyLabel);
    if (envInfo && !envBeforeTest) {
      emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
      pushActiveEnv(
          envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
    }

    genStatement(loop->_body);

    if (envInfo) {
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
    const LoopEnvInfo *envInfo =
        (envIt != loopEnvInfo_.end() &&
         (envIt->second.kind == LoopEnvKind::WhileBodyEnv ||
          envIt->second.kind == LoopEnvKind::WhileTestEnv))
        ? &envIt->second
        : nullptr;
    const bool envCoversTest =
        envInfo && envInfo->kind == LoopEnvKind::WhileTestEnv;

    bindLabel(bodyLabel);
    if (envInfo) {
      emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
      pushActiveEnv(
          envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
    }

    genStatement(loop->_body);

    if (envInfo && !envCoversTest) {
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
    const LoopEnvInfo &info) {
  DirectLabel loopLabel;
  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel updateLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &updateLabel);

  degradeUninitToMaybeInit(curTdzState_);

  // 1. Allocate initEnv and run loop->_init inside it.
  emitCreateInnerLoopEnv(info.envReg, info.iterEnvSize);
  pushActiveEnv(info.iterEnvDepth, info.envReg, info.iterScopeID);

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
  for (const auto &[decl, carryReg] : info.scopedCarryRegs) {
    const DeclStorage &st = declStorage_[decl];
    assert(st.kind == DeclStorage::Kind::EnvSlot);
    emitLoadFromEnv(carryReg, info.envReg, st.index);
  }
  emitLoadConstTrue(info.scopedFirstReg);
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
      emitCreateInnerLoopEnv(info.envReg, info.iterEnvSize);
      if (loopScope) {
        curLexScope_ = loopScope;
      }
      pushActiveEnv(info.iterEnvDepth, info.envReg, info.iterScopeID);

      // Copy loop-carried values into fresh iterEnv and mark DefInit for TDZ.
      for (const auto &[decl, carryReg] : info.scopedCarryRegs) {
        const DeclStorage &st = declStorage_[decl];
        emitStoreToEnv(info.envReg, st.index, carryReg);
        if (declObeysTDZ(decl)) {
          curTdzState_[packPhysicalBindingID(st)] = TdzState::DefInit;
        }
      }

      statementCount_ = headerStmt;

      // Run `update` inside the new iteration's environment on all iterations
      // after the first (matching ES6 CreatePerIterationEnvironment +
      // ESTreeIRGen).
      emitCondJmp1(JmpTrueOp, JmpTrueLongOp, testLabel, info.scopedFirstReg);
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
    for (const auto &[decl, carryReg] : info.scopedCarryRegs) {
      const DeclStorage &st = declStorage_[decl];
      emitLoadFromEnv(carryReg, info.envReg, st.index);
    }
    emitLoadConstFalse(info.scopedFirstReg);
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
  const bool hasOuterHeaderEnv =
      (bodyEnv && bodyEnv->outerScopeID != kInvalidDirectScopeID);

  DirectLabel testLabel;
  DirectLabel bodyLabel;
  DirectLabel updateLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &updateLabel);

  sema::LexicalScope *prevScope = curLexScope_;
  if (hasOuterHeaderEnv) {
    emitCreateInnerLoopEnv(bodyEnv->outerEnvReg, bodyEnv->outerEnvSize);
    pushActiveEnv(
        bodyEnv->outerEnvDepth, bodyEnv->outerEnvReg, bodyEnv->outerScopeID);
  }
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
    if (bodyEnv) {
      if (hasOuterHeaderEnv) {
        emitCreateSiblingLoopEnv(bodyEnv->envReg, bodyEnv->iterEnvSize);
        uint32_t copyTmp = allocTemp();
        for (const LoopEnvInfo::ForVarCopy &vc : bodyEnv->forVarCopies) {
          assert(vc.outerStorage.kind == DeclStorage::Kind::EnvSlot);
          assert(vc.innerStorage.kind == DeclStorage::Kind::EnvSlot);
          emitLoadFromEnv(copyTmp, bodyEnv->outerEnvReg, vc.outerStorage.index);
          emitStoreToEnv(bodyEnv->envReg, vc.innerStorage.index, copyTmp);
          declStorage_[vc.decl] = vc.innerStorage;
          if (declObeysTDZ(vc.decl)) {
            curTdzState_[packPhysicalBindingID(vc.innerStorage)] =
                TdzState::DefInit;
          }
        }
        freeTemp(copyTmp);
        replaceTopActiveEnv(
            bodyEnv->iterEnvDepth, bodyEnv->envReg, bodyEnv->iterScopeID);
      } else {
        emitCreateInnerLoopEnv(bodyEnv->envReg, bodyEnv->iterEnvSize);
        pushActiveEnv(
            bodyEnv->iterEnvDepth, bodyEnv->envReg, bodyEnv->iterScopeID);
        for (const LoopEnvInfo::ForVarCopy &vc : bodyEnv->forVarCopies) {
          assert(vc.outerStorage.kind == DeclStorage::Kind::LocalReg);
          assert(vc.innerStorage.kind == DeclStorage::Kind::EnvSlot);
          emitStoreToEnv(
              bodyEnv->envReg, vc.innerStorage.index, vc.outerStorage.index);
          declStorage_[vc.decl] = vc.innerStorage;
          if (declObeysTDZ(vc.decl)) {
            curTdzState_[packPhysicalBindingID(vc.innerStorage)] =
                TdzState::DefInit;
          }
        }
      }
    }

    genStatement(loop->_body);
    const uint32_t postBodyStmt = statementCount_;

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
          for (const LoopEnvInfo::ForVarCopy &vc : bodyEnv->forVarCopies) {
            emitLoadFromEnv(copyTmp, bodyEnv->envReg, vc.innerStorage.index);
            emitStoreToEnv(
                bodyEnv->outerEnvReg, vc.outerStorage.index, copyTmp);
            declStorage_[vc.decl] = vc.outerStorage;
          }
          freeTemp(copyTmp);
          replaceTopActiveEnv(
              bodyEnv->outerEnvDepth,
              bodyEnv->outerEnvReg,
              bodyEnv->outerScopeID);
        } else {
          for (const LoopEnvInfo::ForVarCopy &vc : bodyEnv->forVarCopies) {
            emitLoadFromEnv(
                vc.outerStorage.index, bodyEnv->envReg, vc.innerStorage.index);
            declStorage_[vc.decl] = vc.outerStorage;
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
  const LoopEnvInfo *envInfo = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForInOfEnv)
      ? &envIt->second
      : nullptr;

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();

  // 1. Allocate head TDZ initialization env BEFORE evaluating `rhs` so any
  //    closure or reference in `rhs` sees the uninitialized loop-head bindings.
  if (envInfo) {
    emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
    pushActiveEnv(envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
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
      ExprVal initVal = genExpr(declarator->_init);
      bool initIsTemp = false;
      uint32_t initReg = materializeToReg(initVal, initIsTemp);
      emitDestructuringStore(declarator->_id, initReg, /* isDeclInit */ true);
      if (initIsTemp)
        freeTemp(initReg);
    }
  }

  // 2. Evaluate `rhs` into a fresh loop-owned `base` temp (GetPNameList boxes
  //    primitive bases in place).
  uint32_t baseReg = allocTemp();
  {
    ExprVal rhsVal = genExpr(loop->_right);
    emitMaterializeInto(rhsVal, baseReg);
    releaseVal(rhsVal);
  }
  if (envInfo) {
    curLexScope_ = prevScope;
    popActiveEnv();
  }

  // 3. Pre-initialize `idx` and `size` and run GetPNameList.
  uint32_t iterReg = allocTemp();
  uint32_t idxReg = allocTemp();
  uint32_t sizeReg = allocTemp();
  uint32_t propReg = allocTemp();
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
    emitGetNextPName(propReg, iterReg, baseReg, idxReg, sizeReg);
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, exitLabel, propReg);

    if (envInfo) {
      emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
      if (loopScope) {
        curLexScope_ = loopScope;
      }
      pushActiveEnv(
          envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
    }
    if (loopScope) {
      emitScopeDeclarations(loopScope);
    }

    if (auto *vd =
            llvh::dyn_cast<ESTree::VariableDeclarationNode>(loop->_left)) {
      auto *declarator = llvh::cast<ESTree::VariableDeclaratorNode>(
          &vd->_declarations.front());
      emitDestructuringStore(declarator->_id, propReg, /* isDeclInit */ true);
    } else {
      emitDestructuringStore(loop->_left, propReg, /* isDeclInit */ false);
    }

    genStatement(loop->_body);

    if (envInfo) {
      curLexScope_ = prevScope;
      popActiveEnv();
    }
    emitJmpTo(getNextLabel);
  }

  curTdzState_ = std::move(preLoopTdz);
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);

  freeTemp(propReg);
  freeTemp(sizeReg);
  freeTemp(idxReg);
  freeTemp(iterReg);
  freeTemp(baseReg);
}

void DirectFuncEmitter::genForOfStatement(ESTree::ForOfStatementNode *loop) {
  assert(!loop->_await && "for-await-of uses IR fallback");

  auto envIt = loopEnvInfo_.find(loop);
  const LoopEnvInfo *envInfo = (envIt != loopEnvInfo_.end() &&
                                envIt->second.kind == LoopEnvKind::ForInOfEnv)
      ? &envIt->second
      : nullptr;

  sema::LexicalScope *prevScope = curLexScope_;
  sema::LexicalScope *loopScope = loop->getScope();

  // 1. Allocate head TDZ initialization env BEFORE evaluating `rhs`.
  if (envInfo) {
    emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
    pushActiveEnv(envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
  }
  if (loopScope) {
    curLexScope_ = loopScope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(loopScope);
  }

  // 2. Evaluate `rhs` into fresh loop-owned `srcOrNext` temp.
  uint32_t srcOrNextReg = allocTemp();
  {
    ExprVal rhsVal = genExpr(loop->_right);
    emitMaterializeInto(rhsVal, srcOrNextReg);
    releaseVal(rhsVal);
  }
  if (envInfo) {
    curLexScope_ = prevScope;
    popActiveEnv();
  }

  // 3. IteratorBegin OUTSIDE this loop's own close handler.
  uint32_t iterReg = allocTemp();
  emitIteratorBegin(iterReg, srcOrNextReg);

  DirectLabel getNextLabel;
  DirectLabel exitLabel;
  ScopedLabel labelGuard(*this, loop, &exitLabel, &getNextLabel);

  // 4. IteratorNext OUTSIDE this loop's own close handler.
  degradeUninitToMaybeInit(curTdzState_);
  TdzStateMap preLoopTdz = curTdzState_;

  uint32_t nextValReg = allocTemp();
  {
    LoopDepthGuard loopGuard{curLoopDepth_};
    bindLabel(getNextLabel);
    emitIteratorNext(nextValReg, iterReg, srcOrNextReg);
    emitCondJmp1(JmpUndefinedOp, JmpUndefinedLongOp, exitLabel, iterReg);

    // 5. Protected binding + body INSIDE this loop's SurroundingTry.
    SurroundingTry forOfTry{};
    enterTry(
        forOfTry,
        [this, iterReg, &getNextLabel](
            ControlFlowChange cfc, DirectLabel *continueTarget) {
          // `continue` targeting THIS `for-of` loop leaves the iterator OPEN;
          // `break`, `return`, or `continue` targeting an outer loop closes it.
          if (cfc == ControlFlowChange::Break ||
              continueTarget != &getNextLabel) {
            emitIteratorClose(iterReg, /* ignoreInnerException */ false);
          }
        });

    if (envInfo) {
      emitCreateInnerLoopEnv(envInfo->envReg, envInfo->iterEnvSize);
      if (loopScope) {
        curLexScope_ = loopScope;
      }
      pushActiveEnv(
          envInfo->iterEnvDepth, envInfo->envReg, envInfo->iterScopeID);
    }
    if (loopScope) {
      emitScopeDeclarations(loopScope);
    }

    if (auto *vd =
            llvh::dyn_cast<ESTree::VariableDeclarationNode>(loop->_left)) {
      auto *declarator = llvh::cast<ESTree::VariableDeclaratorNode>(
          &vd->_declarations.front());
      emitDestructuringStore(
          declarator->_id, nextValReg, /* isDeclInit */ true);
    } else {
      emitDestructuringStore(loop->_left, nextValReg, /* isDeclInit */ false);
    }

    genStatement(loop->_body);

    if (envInfo) {
      curLexScope_ = prevScope;
      popActiveEnv();
    }
    leaveTry(forOfTry);
    emitJmpTo(getNextLabel);

    bindLabel(forOfTry.catchLabel);
    uint32_t exReg = allocTemp();
    emitCatch(exReg);
    emitIteratorClose(iterReg, /* ignoreInnerException */ true);
    emitThrow(exReg);
    freeTemp(exReg);

    finalizeTryHandlers(forOfTry);
  }

  curTdzState_ = std::move(preLoopTdz);
  curLexScope_ = prevScope;
  recordScopeTransitionDebugLoc();
  bindLabel(exitLabel);

  freeTemp(nextValReg);
  freeTemp(iterReg);
  freeTemp(srcOrNextReg);
}

void DirectFuncEmitter::genSwitchStatement(ESTree::SwitchStatementNode *sw) {
  sema::LexicalScope *prevScope = curLexScope_;
  auto restoreScope =
      llvh::make_scope_exit([this, prevScope]() { curLexScope_ = prevScope; });
  if (sema::LexicalScope *scope = sw->getScope()) {
    curLexScope_ = scope;
    recordScopeTransitionDebugLoc();
    emitScopeDeclarations(scope);
  }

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

  // Evaluate discriminant. For comparison-chain switches, snapshot any mutable
  // local into an owned temp so `switch (x) { case (x = 2): ... }` compares
  // against the initial discriminant value!
  ExprVal discrVal = genExpr(sw->_discriminant);
  if (!useUIntSwitch && !useStringSwitch && discrVal.isMutableLocal()) {
    discrVal = copyToTemp(discrVal);
  }
  bool discrIsTemp = false;
  uint32_t discrReg = materializeToReg(discrVal, discrIsTemp);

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

  emitUnwindAndTransfer(
      label.surroundingTry,
      ControlFlowChange::Continue,
      label.continueTarget,
      [this, target = label.continueTarget]() { emitJmpTo(*target); });
}

} // namespace hbc
} // namespace hermes
