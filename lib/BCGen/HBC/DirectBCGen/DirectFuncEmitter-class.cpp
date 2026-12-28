/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "DirectFuncEmitter.h"

#include "hermes/BCGen/HBC/DirectBCGen.h"
#include "hermes/Support/Conversions.h"
#include "llvh/Support/SaveAndRestore.h"

namespace hermes {
namespace hbc {

namespace {

/// \return true if \p node is an anonymous function, arrow function, or class
/// expression that requires runtime `SetFunctionName` when assigned to a
/// computed class field.
bool isAnonymousFunctionDefinition(const ESTree::Node *node) {
  if (!node)
    return false;
  if (auto *fe = llvh::dyn_cast<ESTree::FunctionExpressionNode>(node)) {
    return !fe->_id;
  }
  if (llvh::isa<ESTree::ArrowFunctionExpressionNode>(node)) {
    return true;
  }
  if (auto *ce = llvh::dyn_cast<ESTree::ClassExpressionNode>(node)) {
    return !ce->_id;
  }
  return false;
}

} // namespace

ExprVal DirectFuncEmitter::genClassExpression(
    ESTree::ClassExpressionNode *node,
    uint32_t dstReg,
    Identifier nameHint,
    uint32_t computedNameReg) {
  ScopedLocChange slc(curLoc_, node->getDebugLoc());
  return genClassLike(node, nameHint, dstReg, computedNameReg);
}

void DirectFuncEmitter::genClassDeclaration(
    ESTree::ClassDeclarationNode *node) {
  ExprVal clsVal = genClassLike(node, Identifier{}, kNoReg);
  if (hitWideModeLimit_)
    return;
  if (auto *idNode = llvh::cast_or_null<ESTree::IdentifierNode>(node->_id)) {
    const sema::Decl *decl = semCtx_.getDeclarationDecl(idNode);
    assert(decl && "ClassDeclarationNode missing DeclarationDecl");
    bool clsIsTemp = false;
    uint32_t clsReg = materializeToReg(clsVal, clsIsTemp);
    emitDeclStore(decl, clsReg, /* isDeclInit */ true, idNode->getStartLoc());
    if (clsIsTemp)
      freeTemp(clsReg);
  } else {
    releaseVal(clsVal);
  }
}

ExprVal DirectFuncEmitter::genClassLike(
    ESTree::ClassLikeNode *classNode,
    Identifier nameHint,
    uint32_t dstReg,
    uint32_t computedNameReg) {
  // ECMA-262 §11.2.2: All parts of a class declaration or expression are
  // strict mode code (including heritage expressions, computed keys, and
  // direct eval inside them).
  llvh::SaveAndRestore<bool> strictGuard(strictMode_, true);

  const DirectClassMeta *meta = classMetaMap_.lookup(classNode);
  assert(meta && "ClassLikeNode missing pre-passed DirectClassMeta");

  ESTree::IdentifierNode *id = ESTree::getClassID(classNode);
  Identifier className = id ? Identifier::getFromPointer(id->_name)
      : nameHint.isValid()  ? nameHint
                            : context_.getIdentifier("");
  ESTree::Node *superClassNode = ESTree::getSuperClass(classNode);
  ESTree::ClassBodyNode *classBody = ESTree::getClassBody(classNode);
  assert(classBody && "ClassLikeNode must have a ClassBodyNode");
  auto *classDec =
      ESTree::getDecoration<ESTree::ClassLikeDecoration>(classNode);
  assert(classDec && "ClassLikeNode missing ClassLikeDecoration");

  // 1. Enter `classScope` (P7): create the Environment (and flush any wide
  //    spill) while `curLexScope_` and `curEnvReg_` still reflect the enclosing
  //    outer scope, then switch `curLexScope_` and push `classEnvReg`.
  sema::LexicalScope *const prevLexScope = curLexScope_;
  uint32_t classEnvReg = allocTemp();
  emitCreateInnerLoopEnv(classEnvReg, meta->envSize);
  curLexScope_ = classNode->getScope();
  assert(
      meta->envDepth == curEnvDepth_ + 1 &&
      "classScope envDepth must equal enclosing depth + 1");
  pushActiveEnv(meta->envDepth, classEnvReg, meta->classScopeID);

  auto exitClassScope = [this, prevLexScope, classEnvReg]() {
    curLexScope_ = prevLexScope;
    popActiveEnv();
    freeTemp(classEnvReg);
  };

  // 2. Initialize inner `ClassExprName` binding (P3): Empty/Uninit under
  //    `-Xenable-tdz`, undefined/DefInit under default flags.
  if (meta->classExprNameDecl != nullptr) {
    auto it = declStorage_.find(meta->classExprNameDecl);
    assert(
        it != declStorage_.end() &&
        it->second.kind == DeclStorage::Kind::EnvSlot &&
        it->second.scopeID == meta->classScopeID &&
        "ClassExprName must live in classScope");
    uint32_t initTmp = allocTemp();
    if (enableTDZ_) {
      emitLoadConstEmpty(initTmp);
      emitStoreToEnv(classEnvReg, it->second.index, initTmp);
      curTdzState_[packPhysicalBindingID(it->second)] = TdzState::Uninit;
      recordTdzAtPossibleThrow();
    } else {
      emitLoadConstUndefined(initTmp);
      emitStoreToEnv(classEnvReg, it->second.index, initTmp);
      curTdzState_[packPhysicalBindingID(it->second)] = TdzState::DefInit;
    }
    freeTemp(initTmp);
  }

  // 3. Evaluate `superClass` (if present) into an owned temp register.
  uint32_t superClsReg = kInvalidReg;
  if (superClassNode != nullptr) {
    ExprVal superVal = genExpr(superClassNode);
    if (hitWideModeLimit_) {
      releaseVal(superVal);
      exitClassScope();
      return ExprVal::makeVoid();
    }
    if (superVal.isTemp && superVal.kind == ExprVal::Kind::Reg) {
      superClsReg = superVal.reg;
    } else {
      superClsReg = allocTemp();
      emitMaterializeInto(superVal, superClsReg);
      releaseVal(superVal);
    }
  }

  // 4. Create PrivateName symbols for each PrivateField (source order) plus
  //    `?static_brand` and `?instance_brand` if needed.
  if (!meta->orderedPrivateFields.empty() || meta->hasStaticPrivateMethod ||
      meta->hasInstancePrivateMethod) {
    uint32_t symTmp = allocTemp();
    for (const sema::Decl *pfDecl : meta->orderedPrivateFields) {
      uint32_t descID =
          modCtx_.getOrAddIdentifierID(pfDecl->name.getUnderlyingPointer());
      emitCreatePrivateName(symTmp, descID);
      emitStoreToEnv(
          classEnvReg, meta->privateFieldSlots.at(pfDecl).slot, symTmp);
    }
    if (meta->hasStaticPrivateMethod) {
      uint32_t descID =
          modCtx_.getOrAddIdentifierID(className.getUnderlyingPointer());
      emitCreatePrivateName(symTmp, descID);
      emitStoreToEnv(classEnvReg, meta->staticBrandSlot.slot, symTmp);
    }
    if (meta->hasInstancePrivateMethod) {
      uint32_t descID =
          modCtx_.getOrAddIdentifierID(className.getUnderlyingPointer());
      emitCreatePrivateName(symTmp, descID);
      emitStoreToEnv(classEnvReg, meta->instanceBrandSlot.slot, symTmp);
    }
    freeTemp(symTmp);
  }

  // 5. Enqueue and materialize `<instance_members_initializer:C>` if present.
  if (classDec->instanceElementsInitFunctionInfo != nullptr) {
    assert(
        meta->instElemInitFuncSlot.isValid() &&
        "instElemInitFuncSlot must be allocated");
    uint32_t instInitFuncID = 0;
    const std::pair<const void *, uint8_t> initKey{
        classNode, static_cast<uint8_t>(DirectFuncKind::InstanceElementsInit)};
    auto it = compiledChildIDs_.find(initKey);
    if (it != compiledChildIDs_.end()) {
      instInitFuncID = it->second;
    } else {
      DirectPendingFunc pending{};
      pending.kind = DirectFuncKind::InstanceElementsInit;
      pending.classNode = classNode;
      pending.syntheticSemInfo = classDec->instanceElementsInitFunctionInfo;
      pending.classMeta = meta;
      pending.syntheticName = context_.getIdentifier(
          (llvh::Twine("<instance_members_initializer:") + className.str() +
           ">")
              .str());
      pending.incomingEnvDepth = curEnvDepth_;
      pending.parentDirectScopeID = meta->classScopeID;
      pending.parentScopeTable = &modCtx_.scopeTable;
      pending.incomingCapturedState.homeObjectSlot = meta->prototypeVarSlot;
      pending.incomingCapturedState.clsConstructorSlot = meta->classVarSlot;
      pending.incomingCapturedState.clsInstElemInitSlot =
          meta->instElemInitFuncSlot;
      instInitFuncID = modCtx_.reserveChildFunction(std::move(pending));
      compiledChildIDs_[initKey] = instInitFuncID;
    }
    uint32_t initFnTmp = allocTemp();
    if (instInitFuncID <= UINT16_MAX) {
      emitCreateClosure(initFnTmp, curEnvReg_, instInitFuncID);
    } else {
      emitCreateClosureLongIndex(initFnTmp, curEnvReg_, instInitFuncID);
    }
    emitStoreToEnv(classEnvReg, meta->instElemInitFuncSlot.slot, initFnTmp);
    freeTemp(initFnTmp);
  }

  // 6. Enqueue explicit `constructor` or synthetic `ImplicitConstructor`.
  DirectCapturedState ctorCaptured{};
  ctorCaptured.homeObjectSlot = meta->prototypeVarSlot;
  ctorCaptured.clsConstructorSlot = meta->classVarSlot;
  ctorCaptured.clsInstElemInitSlot = meta->instElemInitFuncSlot;

  uint32_t ctorFuncID = 0;
  if (classDec->implicitCtorFunctionInfo != nullptr) {
    const std::pair<const void *, uint8_t> ctorKey{
        classNode, static_cast<uint8_t>(DirectFuncKind::ImplicitConstructor)};
    auto it = compiledChildIDs_.find(ctorKey);
    if (it != compiledChildIDs_.end()) {
      ctorFuncID = it->second;
    } else {
      DirectPendingFunc pending{};
      pending.kind = DirectFuncKind::ImplicitConstructor;
      pending.classNode = classNode;
      pending.syntheticSemInfo = classDec->implicitCtorFunctionInfo;
      pending.classMeta = meta;
      pending.syntheticName = className;
      pending.incomingEnvDepth = curEnvDepth_;
      pending.parentDirectScopeID = meta->classScopeID;
      pending.parentScopeTable = &modCtx_.scopeTable;
      pending.incomingCapturedState = ctorCaptured;
      ctorFuncID = modCtx_.reserveChildFunction(std::move(pending));
      compiledChildIDs_[ctorKey] = ctorFuncID;
    }
  } else {
    ESTree::MethodDefinitionNode *consMethodNode = nullptr;
    for (ESTree::Node &elem : classBody->_body) {
      if (auto *method = llvh::dyn_cast<ESTree::MethodDefinitionNode>(&elem);
          method && method->_kind == kw_.identConstructor) {
        consMethodNode = method;
        break;
      }
    }
    assert(consMethodNode && "no explicit or implicit constructor found");
    auto *ctorFn =
        llvh::cast<ESTree::FunctionExpressionNode>(consMethodNode->_value);
    const std::pair<const void *, uint8_t> ctorKey{
        ctorFn, static_cast<uint8_t>(DirectFuncKind::Regular)};
    auto it = compiledChildIDs_.find(ctorKey);
    if (it != compiledChildIDs_.end()) {
      ctorFuncID = it->second;
    } else {
      auto *bodyBlock = ESTree::getBlockStatement(ctorFn);
      const bool isLazyStub = (bodyBlock && bodyBlock->isLazyFunctionBody);
      if (!isLazyStub && !isDirectBCFunctionSupported(ctorFn)) {
        ctorFuncID = modCtx_.bm.getNumFunctions();
        modCtx_.bm.addFunction();
        DirectBatchTransaction::DirectPendingFallback fb{};
        fb.funcID = ctorFuncID;
        fb.funcNode = ctorFn;
        fb.parentNode = consMethodNode;
        fb.originalName = className;
        fb.parentDirectScopeID = meta->classScopeID;
        fb.parentScopeTable = &modCtx_.scopeTable;
        fb.incomingCapturedState = ctorCaptured;
        fb.isLazyRoot = false;
        recordDirectFallbackReservation();
        modCtx_.tx.pendingFallbacks.push_back(std::move(fb));
        compiledChildIDs_[ctorKey] = ctorFuncID;
      } else {
        DirectPendingFunc pending{};
        pending.kind = DirectFuncKind::Regular;
        pending.funcNode = ctorFn;
        pending.parentNode = consMethodNode;
        pending.originalName = className;
        pending.incomingEnvDepth = curEnvDepth_;
        pending.parentDirectScopeID = meta->classScopeID;
        pending.parentScopeTable = &modCtx_.scopeTable;
        pending.incomingCapturedState = ctorCaptured;
        pending.isGlobalProgram = false;
        pending.isLazyStub = isLazyStub;
        ctorFuncID = modCtx_.reserveChildFunction(std::move(pending));
        compiledChildIDs_[ctorKey] = ctorFuncID;
      }
    }
  }

  // 7. Create class constructor and prototype home object.
  uint32_t clsReg = allocTemp();
  uint32_t protoReg = allocTemp();
  if (superClassNode != nullptr) {
    emitCreateDerivedClass(
        clsReg, protoReg, curEnvReg_, superClsReg, ctorFuncID);
    freeTemp(superClsReg);
  } else {
    emitCreateBaseClass(clsReg, protoReg, curEnvReg_, ctorFuncID);
  }

  // Name anonymous computed-property / computed-field classes immediately
  // after constructor creation so static methods (e.g. `static name()`),
  // static fields (e.g. `static observed = this.name`), and static blocks see
  // the assigned name and can override it.
  if (computedNameReg != kNoReg) {
    bool zeroIsTemp = false;
    uint32_t zeroReg = getConstReg(ExprVal::makeNumber(0.0), zeroIsTemp);
    uint32_t tmpDst = allocTemp();
    uint32_t sfnArgs[3] = {clsReg, computedNameReg, zeroReg};
    emitBuiltinCall(
        tmpDst, BuiltinMethod::HermesBuiltin_setFunctionName, sfnArgs);
    freeTemp(tmpDst);
    if (zeroIsTemp)
      freeTemp(zeroReg);
  }

  // 8. Single pass over `classBody->_body`: define methods/accessors and
  //    evaluate computed field keys in ES-spec source order.
  llvh::SmallVector<char, 32> keyBuffer;
  for (ESTree::Node &elem : classBody->_body) {
    if (auto *method = llvh::dyn_cast<ESTree::MethodDefinitionNode>(&elem)) {
      if (method->_kind == kw_.identConstructor)
        continue;
      const bool isStatic = method->_static;
      const EnvSlotRef homeObjectSlot =
          isStatic ? meta->classVarSlot : meta->prototypeVarSlot;
      auto *methodFn =
          llvh::cast<ESTree::FunctionExpressionNode>(method->_value);

      if (auto *pn = llvh::dyn_cast<ESTree::PrivateNameNode>(method->_key)) {
        auto *pnId = llvh::cast<ESTree::IdentifierNode>(pn->_id);
        Identifier baseName = context_.getPrivateNameIdentifier(pnId->_name);
        Identifier privateNameHint;
        if (method->_kind == kw_.identGet) {
          privateNameHint = context_.getIdentifier(
              (llvh::Twine("get ") + baseName.str()).str());
        } else if (method->_kind == kw_.identSet) {
          privateNameHint = context_.getIdentifier(
              (llvh::Twine("set ") + baseName.str()).str());
        } else {
          privateNameHint = baseName;
        }
        uint32_t fnReg = allocTemp();
        emitClosureForNode(
            fnReg, methodFn, privateNameHint, homeObjectSlot, method);
        const sema::Decl *decl = semCtx_.getExpressionDecl(pnId);
        assert(decl && "private method key must have resolved Decl");
        const DirectPrivateSlotInfo &pInfo = meta->privateMethodSlots.at(decl);
        // Standalone PrivateMethod, PrivateGetter, and standalone PrivateSetter
        // store their closure in funcOrGetterSlot; only PrivateGetterSetter's
        // setter stores into setterSlot (P2).
        if (decl->kind == sema::Decl::Kind::PrivateGetterSetter &&
            method->_kind == kw_.identSet) {
          emitStoreToEnv(classEnvReg, pInfo.setterSlot.slot, fnReg);
        } else {
          emitStoreToEnv(classEnvReg, pInfo.funcOrGetterSlot.slot, fnReg);
        }
        freeTemp(fnReg);
        continue;
      }

      uint32_t keyReg = kInvalidReg;
      Identifier methodNameHint{};
      if (method->_computed) {
        ExprVal keyVal = genExpr(method->_key);
        if (hitWideModeLimit_) {
          releaseVal(keyVal);
          freeTemp(protoReg);
          freeTemp(clsReg);
          exitClassScope();
          return ExprVal::makeVoid();
        }
        bool rawKeyIsTemp = false;
        uint32_t rawKeyReg = materializeToReg(keyVal, rawKeyIsTemp);
        keyReg = rawKeyIsTemp ? rawKeyReg : allocTemp();
        emitToPropertyKey(keyReg, rawKeyReg);
      } else {
        keyBuffer.clear();
        llvh::StringRef propStr = propertyKeyAsString(keyBuffer, method->_key);
        if (method->_kind == kw_.identGet) {
          methodNameHint =
              context_.getIdentifier((llvh::Twine("get ") + propStr).str());
        } else if (method->_kind == kw_.identSet) {
          methodNameHint =
              context_.getIdentifier((llvh::Twine("set ") + propStr).str());
        } else {
          methodNameHint = context_.getIdentifier(propStr);
        }
        keyReg = allocTemp();
        emitLoadConstStringByID(keyReg, modCtx_.getOrAddStringID(propStr));
      }

      uint32_t fnReg = allocTemp();
      emitClosureForNode(
          fnReg, methodFn, methodNameHint, homeObjectSlot, method);

      if (method->_computed) {
        int prefix = 0;
        if (method->_kind == kw_.identGet) {
          prefix = 1;
        } else if (method->_kind == kw_.identSet) {
          prefix = 2;
        }
        uint32_t prefReg = allocTemp();
        emitLoadConstNumber(prefReg, static_cast<double>(prefix));
        uint32_t tmpDst = allocTemp();
        uint32_t sfnArgs[3] = {fnReg, keyReg, prefReg};
        emitBuiltinCall(
            tmpDst, BuiltinMethod::HermesBuiltin_setFunctionName, sfnArgs);
        freeTemp(tmpDst);
        freeTemp(prefReg);
      }

      uint32_t targetReg = isStatic ? clsReg : protoReg;
      if (method->_kind == kw_.identGet) {
        bool undefIsTemp = false;
        uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
        emitDefineOwnGetterSetterByVal(
            targetReg, keyReg, fnReg, undefReg, /* enumerable */ 0);
        if (undefIsTemp)
          freeTemp(undefReg);
      } else if (method->_kind == kw_.identSet) {
        bool undefIsTemp = false;
        uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
        emitDefineOwnGetterSetterByVal(
            targetReg, keyReg, undefReg, fnReg, /* enumerable */ 0);
        if (undefIsTemp)
          freeTemp(undefReg);
      } else {
        assert(method->_kind == kw_.identMethod && "unhandled method kind");
        emitDefineOwnByVal(targetReg, fnReg, keyReg, /* enumerable */ 0);
      }

      freeTemp(fnReg);
      freeTemp(keyReg);
      continue;
    }

    if (auto *prop = llvh::dyn_cast<ESTree::ClassPropertyNode>(&elem)) {
      if (prop->_computed) {
        ExprVal keyVal = genExpr(prop->_key);
        if (hitWideModeLimit_) {
          releaseVal(keyVal);
          freeTemp(protoReg);
          freeTemp(clsReg);
          exitClassScope();
          return ExprVal::makeVoid();
        }
        bool rawKeyIsTemp = false;
        uint32_t rawKeyReg = materializeToReg(keyVal, rawKeyIsTemp);
        uint32_t keyReg = rawKeyIsTemp ? rawKeyReg : allocTemp();
        emitToPropertyKey(keyReg, rawKeyReg);
        emitStoreToEnv(
            classEnvReg, meta->computedKeySlots.at(prop).slot, keyReg);
        freeTemp(keyReg);
      }
    }
  }

  // 9. Initialize inner `ClassExprName`, `classVarSlot`, and
  //    `prototypeVarSlot`.
  if (meta->classExprNameDecl != nullptr) {
    emitDeclStore(meta->classExprNameDecl, clsReg, /* isDeclInit */ true);
  }
  emitStoreToEnv(classEnvReg, meta->classVarSlot.slot, clsReg);
  emitStoreToEnv(classEnvReg, meta->prototypeVarSlot.slot, protoReg);
  freeTemp(protoReg);

  // 10. Stamp static private brand onto `clsReg` before static initializers run
  //     so static fields and static blocks can invoke static private methods.
  if (meta->hasStaticPrivateMethod) {
    uint32_t brandTmp = allocTemp();
    emitLoadFromEnv(brandTmp, classEnvReg, meta->staticBrandSlot.slot);
    bool undefIsTemp = false;
    uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
    emitAddOwnPrivateBySym(clsReg, undefReg, brandTmp);
    if (undefIsTemp)
      freeTemp(undefReg);
    freeTemp(brandTmp);
  }

  // 11. Enqueue, instantiate, and invoke `<static_elements_initializer:C>`.
  if (classDec->staticElementsInitFunctionInfo != nullptr) {
    uint32_t staticInitFuncID = 0;
    const std::pair<const void *, uint8_t> staticKey{
        classNode, static_cast<uint8_t>(DirectFuncKind::StaticElementsInit)};
    auto it = compiledChildIDs_.find(staticKey);
    if (it != compiledChildIDs_.end()) {
      staticInitFuncID = it->second;
    } else {
      DirectPendingFunc pending{};
      pending.kind = DirectFuncKind::StaticElementsInit;
      pending.classNode = classNode;
      pending.syntheticSemInfo = classDec->staticElementsInitFunctionInfo;
      pending.classMeta = meta;
      pending.syntheticName = context_.getIdentifier(
          (llvh::Twine("<static_elements_initializer:") + className.str() + ">")
              .str());
      pending.className = className;
      pending.incomingEnvDepth = curEnvDepth_;
      pending.parentDirectScopeID = meta->classScopeID;
      pending.parentScopeTable = &modCtx_.scopeTable;
      pending.incomingCapturedState.homeObjectSlot = meta->classVarSlot;
      pending.incomingCapturedState.clsConstructorSlot = meta->classVarSlot;
      pending.incomingCapturedState.clsInstElemInitSlot =
          meta->instElemInitFuncSlot;
      staticInitFuncID = modCtx_.reserveChildFunction(std::move(pending));
      compiledChildIDs_[staticKey] = staticInitFuncID;
    }
    uint32_t staticFnReg = allocTemp();
    if (staticInitFuncID <= UINT16_MAX) {
      emitCreateClosure(staticFnReg, curEnvReg_, staticInitFuncID);
    } else {
      emitCreateClosureLongIndex(staticFnReg, curEnvReg_, staticInitFuncID);
    }
    uint32_t callRetTmp = allocTemp();
    emitCallSequenceVals(callRetTmp, staticFnReg, clsReg, {});
    freeTemp(callRetTmp);
    freeTemp(staticFnReg);
  }

  // 12. Exit `classScope` cleanly (P7).
  exitClassScope();

  // 13. Deliver `clsReg` to caller's destination (never aliasing a user local
  //     during class evaluation).
  if (dstReg != kNoReg && dstReg != clsReg) {
    emitMov(dstReg, clsReg);
    freeTemp(clsReg);
    return ExprVal::makeReg(dstReg, /* isTemp */ false);
  }
  return ExprVal::makeReg(clsReg, /* isTemp */ true);
}

void DirectFuncEmitter::emitClassFieldInit(
    uint32_t targetReg,
    ESTree::ClassPropertyNode *prop) {
  ScopedLocChange slc(curLoc_, prop->getDebugLoc());
  ++statementCount_;

  if (prop->_computed) {
    EnvSlotRef keySlot = classMeta_->computedKeySlots.at(prop);
    bool keyEnvIsTemp = false;
    uint32_t keyEnvReg = loadEnvRegForDepth(keySlot.envDepth, keyEnvIsTemp);
    uint32_t keyReg = allocTemp();
    emitLoadFromEnv(keyReg, keyEnvReg, keySlot.slot);
    if (keyEnvIsTemp)
      freeTemp(keyEnvReg);

    auto *anonClass =
        llvh::dyn_cast_or_null<ESTree::ClassExpressionNode>(prop->_value);
    if (anonClass && anonClass->_id) {
      anonClass = nullptr;
    }
    ExprVal val = anonClass
        ? genClassExpression(anonClass, kNoReg, Identifier{}, keyReg)
        : (prop->_value ? genExpr(prop->_value, kNoReg, Identifier{})
                        : ExprVal::makeUndefined());
    if (hitWideModeLimit_) {
      releaseVal(val);
      freeTemp(keyReg);
      return;
    }
    bool valIsTemp = false;
    uint32_t valReg = materializeToReg(val, valIsTemp);

    if (!anonClass && isAnonymousFunctionDefinition(prop->_value)) {
      bool zeroIsTemp = false;
      uint32_t zeroReg = getConstReg(ExprVal::makeNumber(0.0), zeroIsTemp);
      uint32_t tmpDst = allocTemp();
      uint32_t sfnArgs[3] = {valReg, keyReg, zeroReg};
      emitBuiltinCall(
          tmpDst, BuiltinMethod::HermesBuiltin_setFunctionName, sfnArgs);
      freeTemp(tmpDst);
      if (zeroIsTemp)
        freeTemp(zeroReg);
    }

    emitDefineOwnByVal(targetReg, valReg, keyReg, /* enumerable */ 1);
    if (valIsTemp)
      freeTemp(valReg);
    freeTemp(keyReg);
    return;
  }

  llvh::SmallVector<char, 32> keyBuffer;
  llvh::StringRef propStr = propertyKeyAsString(keyBuffer, prop->_key);
  Identifier nameHint = context_.getIdentifier(propStr);

  ExprVal val = prop->_value ? genExpr(prop->_value, kNoReg, nameHint)
                             : ExprVal::makeUndefined();
  if (hitWideModeLimit_) {
    releaseVal(val);
    return;
  }
  bool valIsTemp = false;
  uint32_t valReg = materializeToReg(val, valIsTemp);

  if (toArrayIndex(propStr)) {
    // DefineOwnByIndex[L] does not propagate VM exceptions (intended only for
    // freshly allocated literals); class fields can target frozen objects or
    // Proxies returned by `super()`, so use DefineOwnByVal for array indices.
    uint32_t keyReg = allocTemp();
    emitLoadConstStringByID(keyReg, modCtx_.getOrAddStringID(propStr));
    emitDefineOwnByVal(targetReg, valReg, keyReg, /* enumerable */ 1);
    freeTemp(keyReg);
  } else {
    emitPropDefineOwnById(
        targetReg, valReg, modCtx_.getOrAddIdentifierID(propStr));
  }
  if (valIsTemp)
    freeTemp(valReg);
}

void DirectFuncEmitter::emitInstanceElementsInitBody() {
  emitPrologue();
  if (hitWideModeLimit_)
    return;

  assert(classNode_ && classMeta_ && "InstanceElementsInit requires classMeta");

  uint32_t thisParamReg = thisReg_;
  bool thisParamIsTemp = false;
  if (thisParamReg == kInvalidReg) {
    thisParamReg = allocTemp();
    thisParamIsTemp = true;
    emitLoadParam(thisParamReg, 0);
  }

  bool hasCheckedDoubleInit = false;
  auto checkForDoubleInit = [&](uint32_t symReg) {
    if (hasCheckedDoubleInit)
      return;
    hasCheckedDoubleInit = true;
    uint32_t hasPrivReg = allocTemp();
    emitPrivateIsIn(hasPrivReg, symReg, thisParamReg);
    DirectLabel continueLabel;
    emitCondJmp1(JmpFalseOp, JmpFalseLongOp, continueLabel, hasPrivReg);
    freeTemp(hasPrivReg);
    emitThrowTypeError("Cannot initialize private field twice.");
    bindLabel(continueLabel);
  };

  // Stamp instance private brand BEFORE running any field initializers so
  // field initializer expressions can call private methods on `this`.
  if (classMeta_->hasInstancePrivateMethod) {
    bool envIsTemp = false;
    uint32_t envReg =
        loadEnvRegForDepth(classMeta_->instanceBrandSlot.envDepth, envIsTemp);
    uint32_t brandReg = allocTemp();
    emitLoadFromEnv(brandReg, envReg, classMeta_->instanceBrandSlot.slot);
    if (envIsTemp)
      freeTemp(envReg);
    checkForDoubleInit(brandReg);
    bool undefIsTemp = false;
    uint32_t undefReg = getConstReg(ExprVal::makeUndefined(), undefIsTemp);
    emitAddOwnPrivateBySym(thisParamReg, undefReg, brandReg);
    if (undefIsTemp)
      freeTemp(undefReg);
    freeTemp(brandReg);
  }

  ESTree::ClassBodyNode *classBody = ESTree::getClassBody(classNode_);
  for (ESTree::Node &elem : classBody->_body) {
    if (auto *prop = llvh::dyn_cast<ESTree::ClassPropertyNode>(&elem)) {
      if (prop->_static)
        continue;
      emitClassFieldInit(thisParamReg, prop);
      if (hitWideModeLimit_) {
        if (thisParamIsTemp)
          freeTemp(thisParamReg);
        return;
      }
      continue;
    }

    if (auto *privProp =
            llvh::dyn_cast<ESTree::ClassPrivatePropertyNode>(&elem)) {
      if (privProp->_static)
        continue;
      ScopedLocChange slc(curLoc_, privProp->getDebugLoc());
      ++statementCount_;

      auto *privateNameID = llvh::cast<ESTree::IdentifierNode>(privProp->_key);
      const sema::Decl *decl = resolveIdentDecl(privateNameID);
      assert(decl && "ClassPrivatePropertyNode key must have resolved Decl");
      EnvSlotRef symSlot = classMeta_->privateFieldSlots.at(decl);
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForDepth(symSlot.envDepth, envIsTemp);
      uint32_t symReg = allocTemp();
      emitLoadFromEnv(symReg, envReg, symSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);

      // Evaluate initializer BEFORE double-init check per ES spec.
      Identifier nameHint =
          context_.getPrivateNameIdentifier(privateNameID->_name);
      ExprVal val = privProp->_value
          ? genExpr(privProp->_value, kNoReg, nameHint)
          : ExprVal::makeUndefined();
      if (hitWideModeLimit_) {
        releaseVal(val);
        freeTemp(symReg);
        if (thisParamIsTemp)
          freeTemp(thisParamReg);
        return;
      }
      bool valIsTemp = false;
      uint32_t valReg = materializeToReg(val, valIsTemp);

      checkForDoubleInit(symReg);
      emitAddOwnPrivateBySym(thisParamReg, valReg, symReg);

      if (valIsTemp)
        freeTemp(valReg);
      freeTemp(symReg);
    }
  }

  if (thisParamIsTemp)
    freeTemp(thisParamReg);
  emitEpilogue();
}

void DirectFuncEmitter::emitStaticElementsInitBody() {
  emitPrologue();
  if (hitWideModeLimit_)
    return;

  assert(classNode_ && classMeta_ && "StaticElementsInit requires classMeta");

  uint32_t classReg = thisReg_;
  bool classRegIsTemp = false;
  if (classReg == kInvalidReg) {
    classReg = allocTemp();
    classRegIsTemp = true;
    emitLoadParam(classReg, 0);
  }

  size_t staticBlockIdx = 0;
  ESTree::ClassBodyNode *classBody = ESTree::getClassBody(classNode_);
  for (ESTree::Node &elem : classBody->_body) {
    if (auto *prop = llvh::dyn_cast<ESTree::ClassPropertyNode>(&elem)) {
      if (!prop->_static)
        continue;
      emitClassFieldInit(classReg, prop);
      if (hitWideModeLimit_) {
        if (classRegIsTemp)
          freeTemp(classReg);
        return;
      }
      continue;
    }

    if (auto *privProp =
            llvh::dyn_cast<ESTree::ClassPrivatePropertyNode>(&elem)) {
      if (!privProp->_static)
        continue;
      ScopedLocChange slc(curLoc_, privProp->getDebugLoc());
      ++statementCount_;

      auto *privateNameID = llvh::cast<ESTree::IdentifierNode>(privProp->_key);
      const sema::Decl *decl = resolveIdentDecl(privateNameID);
      assert(decl && "ClassPrivatePropertyNode key must have resolved Decl");
      EnvSlotRef symSlot = classMeta_->privateFieldSlots.at(decl);
      bool envIsTemp = false;
      uint32_t envReg = loadEnvRegForDepth(symSlot.envDepth, envIsTemp);
      uint32_t symReg = allocTemp();
      emitLoadFromEnv(symReg, envReg, symSlot.slot);
      if (envIsTemp)
        freeTemp(envReg);

      Identifier nameHint =
          context_.getPrivateNameIdentifier(privateNameID->_name);
      ExprVal val = privProp->_value
          ? genExpr(privProp->_value, kNoReg, nameHint)
          : ExprVal::makeUndefined();
      if (hitWideModeLimit_) {
        releaseVal(val);
        freeTemp(symReg);
        if (classRegIsTemp)
          freeTemp(classReg);
        return;
      }
      bool valIsTemp = false;
      uint32_t valReg = materializeToReg(val, valIsTemp);

      emitAddOwnPrivateBySym(classReg, valReg, symReg);

      if (valIsTemp)
        freeTemp(valReg);
      freeTemp(symReg);
      continue;
    }

    if (auto *sb = llvh::dyn_cast<ESTree::StaticBlockNode>(&elem)) {
      ScopedLocChange slc(curLoc_, sb->getDebugLoc());
      ++statementCount_;

      // Use one coherent parent-environment tuple (P6) so `(envReg,
      // incomingEnvDepth, parentDirectScopeID, parentScopeTable)` always refer
      // to the exact same physical Environment in both non-debug and
      // DebugInfoSetting::ALL modes.
      ClosureParentEnv parentEnv = getClosureParentEnv();

      uint32_t sbFuncID = 0;
      const std::pair<const void *, uint8_t> sbKey{
          sb, static_cast<uint8_t>(DirectFuncKind::StaticBlock)};
      auto it = compiledChildIDs_.find(sbKey);
      if (it != compiledChildIDs_.end()) {
        sbFuncID = it->second;
      } else {
        DirectPendingFunc pending{};
        pending.kind = DirectFuncKind::StaticBlock;
        pending.staticBlockNode = sb;
        pending.syntheticSemInfo = sb->functionInfo;
        pending.classMeta = classMeta_;
        pending.syntheticName = context_.getIdentifier(
            (llvh::Twine("<") + className_.str() + ":static_block_" +
             llvh::Twine(staticBlockIdx) + ">")
                .str());
        pending.incomingEnvDepth = parentEnv.incomingEnvDepth;
        pending.parentDirectScopeID = parentEnv.parentDirectScopeID;
        pending.parentScopeTable = parentEnv.parentScopeTable;
        pending.incomingCapturedState.homeObjectSlot = classMeta_->classVarSlot;
        pending.incomingCapturedState.clsConstructorSlot =
            classMeta_->classVarSlot;
        pending.incomingCapturedState.clsInstElemInitSlot =
            classMeta_->instElemInitFuncSlot;
        sbFuncID = modCtx_.reserveChildFunction(std::move(pending));
        compiledChildIDs_[sbKey] = sbFuncID;
      }
      ++staticBlockIdx;

      uint32_t sbFnReg = allocTemp();
      if (sbFuncID <= UINT16_MAX) {
        emitCreateClosure(sbFnReg, parentEnv.envReg, sbFuncID);
      } else {
        emitCreateClosureLongIndex(sbFnReg, parentEnv.envReg, sbFuncID);
      }
      if (parentEnv.envIsTemp)
        freeTemp(parentEnv.envReg);

      uint32_t callRetTmp = allocTemp();
      emitCallSequenceVals(callRetTmp, sbFnReg, classReg, {});
      freeTemp(callRetTmp);
      freeTemp(sbFnReg);
    }
  }

  if (classRegIsTemp)
    freeTemp(classReg);
  emitEpilogue();
}

void DirectFuncEmitter::emitStaticBlockBody() {
  emitPrologue();
  if (hitWideModeLimit_)
    return;

  assert(staticBlockNode_ && "StaticBlock requires staticBlockNode_");
  for (ESTree::Node &stmt : staticBlockNode_->_body) {
    genStatement(&stmt);
    if (hitWideModeLimit_)
      return;
  }

  emitEpilogue();
}

} // namespace hbc
} // namespace hermes
