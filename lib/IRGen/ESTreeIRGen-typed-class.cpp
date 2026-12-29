/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "ESTreeIRGen.h"
#include "llvh/ADT/ScopeExit.h"

namespace hermes {
namespace irgen {

namespace {

/// Call the appropriate callback for every member of \p type that is backed by
/// a Variable rather than stored on the object. Generic method declarations
/// are skipped because their concrete specializations are handled separately.
/// \p onField defaults to a no-op, for callers that only care about methods.
template <
    typename OnMethod,
    typename OnField = void (*)(const flow::ClassType::Field &)>
void forEachVariableBackedClassMember(
    flow::ClassType *type,
    OnMethod &&onMethod,
    OnField &&onField = [](const flow::ClassType::Field &) {}) {
  if (!type)
    return;

  /// Call onMethod for any non-generic method.
  /// Specialized generics are handled separately via getSpecializedMethodDecls.
  auto visitMethod = [&onMethod](ESTree::MethodDefinitionNode *method) {
    if (!method)
      return;
    if (llvh::cast<ESTree::FunctionExpressionNode>(method->_value)
            ->_typeParameters)
      return;
    onMethod(method);
  };

  for (const flow::ClassType::Field &field : type->getFields()) {
    if (field.isStoredOnObject())
      continue;

    if (!field.isMethod()) {
      onField(field);
      continue;
    }

    if (field.isOverloaded()) {
      for (const auto &overload : field.overloads)
        visitMethod(overload.first);
      continue;
    }

    visitMethod(field.method);
    // getter is stored in field.method, so that's already covered.
    visitMethod(field.setterMethod);
  }
}

} // namespace

void ESTreeIRGen::genClassDeclaration(ESTree::ClassDeclarationNode *node) {
  auto *id = llvh::cast<ESTree::IdentifierNode>(node->_id);
  sema::Decl *decl = getIDDecl(id);
  if (decl->generic) {
    // Skip generics that aren't specialized.
    return;
  }

  flow::Type *declType = flowContext_.findDeclType(decl);
  flow::ClassConstructorType *consType =
      llvh::dyn_cast_or_null<flow::ClassConstructorType>(
          declType ? declType->info : nullptr);

  // If the class is not annotated with a type, it is legacy.
  if (!consType) {
    genLegacyClassDeclaration(node);
    return;
  }

  flow::ClassType *classType = consType->getClassTypeInfo();
  genTypedClassLike(node, classType, classType->getClassName(), decl);
}

Value *ESTreeIRGen::genClassExpression(
    ESTree::ClassExpressionNode *node,
    Identifier nameHint) {
  flow::Type *type = flowContext_.findNodeType(node);
  auto *consType = llvh::dyn_cast_or_null<flow::ClassConstructorType>(
      type ? type->info : nullptr);

  // If the class is not annotated with a type, it is legacy.
  if (!consType)
    return genLegacyClassExpression(node, nameHint);

  // This is the possibly empty scope containing the class expression name.
  emitScopeDeclarations(node->getScope());
  ESTree::IdentifierNode *id = ESTree::getClassID(node);
  Identifier className = id ? Identifier::getFromPointer(id->_name)
      : nameHint.isValid()  ? nameHint
                            : Builder.createIdentifier("");
  return genTypedClassLike(
      node,
      consType->getClassTypeInfo(),
      className,
      id ? getIDDecl(id) : nullptr);
}

Value *ESTreeIRGen::genTypedClassLike(
    ESTree::ClassLikeNode *node,
    flow::ClassType *classType,
    Identifier className,
    sema::Decl *decl) {
  const bool isExpression = llvh::isa<ESTree::ClassExpressionNode>(node);
  ESTree::Node *superClassNode = ESTree::getSuperClass(node);
  Value *superClass = nullptr;
  // The closure of the constructor of the superclass, if super() calls load it
  // from a Variable.
  Value *superConstructor = nullptr;
  if (superClassNode) {
    superClass = genExpression(superClassNode);
    const ClassConstructorInfo *superInfo = findClassConstructor(
        classType->getSuperClassInfo(), superClassNode, "extend");
    if (!superInfo)
      return Builder.getLiteralUndefined();
    if (isExpression || superInfo->isExpression) {
      Variable *constructorVar = superInfo->constructorVar;
      // There is nothing to check if the superclass is given by the name of its
      // declaration.
      auto *superClassID = llvh::cast<ESTree::IdentifierNode>(superClassNode);
      if (getDeclData(getIDDecl(superClassID)) != constructorVar)
        emitSuperClassCheck(superClass, *superInfo);
      // Do not take it from superClass, even if the check guarantees that it is
      // the same. The optimizer may know that it is not, and would inline the
      // constructor of a larger instance into code that is never reached. The
      // Variable of a name can have other types, but not at this point.
      superConstructor = Builder.createUnionNarrowTrustedInst(
          Builder.createLoadFrameInst(
              emitResolveScopeInstIfNeeded(constructorVar->getParent()),
              constructorVar),
          superInfo->constructorFunc->getClassConstructorType());
    }
  }

  // Push a new typed class context.
  TypedClassContext savedClsCtx = curFunction()->typedClassContext;
  curFunction()->typedClassContext = {node, classType, className};
  // Pop the class context on function exit.
  auto popClsContext = llvh::make_scope_exit([&savedClsCtx, this]() {
    curFunction()->typedClassContext = savedClsCtx;
  });

  // Store the Variable-backed closure for a method.
  auto emitMethodClosure = [this](ESTree::MethodDefinitionNode *method) {
    sema::Decl *decl =
        semCtx_.getExpressionDecl(ESTree::getPropertyIdentifier(method->_key));
    assert(decl && "Variable-backed method must have a declaration");
    emitTypedClassMethodClosureStore(method, decl);
  };
  forEachVariableBackedClassMember(
      classType->getHomeObjectTypeInfo(), emitMethodClosure);
  forEachVariableBackedClassMember(
      classType->getStaticObjectTypeInfo(), emitMethodClosure);

  // Create the implicit field initializer function; store the closure
  // for it in a variable, and save that variable in a table indexed by
  // the ClassDeclarationNode.
  emitCreateTypedFieldInitFunction();

  // Emit the explicit constructor, if present.
  Value *consFunction;
  if (ESTree::MethodDefinitionNode *consMethod = semCtx_.getConstructor(node)) {
    // Check that 'super()' call is the first statement in SH for derived
    // classes.
    // TODO: This is intentionally overly restrictive. In the future, we can
    // check that super() call happens prior to any function calls or 'this'
    // accesses.
    if (superClassNode) {
      // Attempt to extract the super() call from the first statement of the
      // block.
      ESTree::NodeList &blockStmtBody =
          llvh::cast<ESTree::BlockStatementNode>(
              llvh::cast<ESTree::FunctionExpressionNode>(consMethod->_value)
                  ->_body)
              ->_body;
      ESTree::Node *firstStatement = nullptr;
      for (ESTree::Node &it : blockStmtBody) {
        firstStatement = &it;
        auto *exprSt = llvh::dyn_cast<ESTree::ExpressionStatementNode>(&it);
        // Skip directives.
        if (!exprSt || !exprSt->_directive) {
          break;
        }
      }
      ESTree::ExpressionStatementNode *exprStatement =
          llvh::dyn_cast_or_null<ESTree::ExpressionStatementNode>(
              firstStatement);
      ESTree::CallExpressionNode *superCall = exprStatement
          ? llvh::dyn_cast<ESTree::CallExpressionNode>(
                exprStatement->_expression)
          : nullptr;
      if (!superCall || !llvh::isa<ESTree::SuperNode>(superCall->_callee)) {
        Mod->getContext().getSourceErrorManager().error(
            node->getSourceRange(),
            "first statement in derived class constructor must be super();");
      }
    }

    consFunction = genFunctionExpression(
        llvh::cast<ESTree::FunctionExpressionNode>(consMethod->_value),
        className,
        superClassNode,
        superClassNode ? Function::DefinitionKind::ES6DerivedConstructor
                       : Function::DefinitionKind::ES6BaseConstructor);
  } else {
    // The constructor is implicit.
    consFunction = genTypedImplicitConstructor(className, superClass);
  }

  // The value of a declaration is the closure of the constructor, that of an
  // expression is made from the closure of its factory, further down.
  ClassExpressionFactory factory{};
  if (isExpression) {
    factory = getClassExpressionFactory(
        llvh::cast<CreateFunctionInst>(consFunction)->getFunctionCode());
  } else {
    emitStore(consFunction, getDeclData(decl), true);
  }

  // Create and populate the "prototype" property (vtable).
  // Must be done even if there are no methods to enable 'instanceof'.
  Value *vtable;
  if (superClass) {
    Value *superHomeObject =
        emitLoadTypedHomeObject(classType->getSuperClassInfo());
    // TODO: This will be known to be the actual type when we properly use an
    // instruction for class creation, but for now we need an object here
    // because we want to use PrLoad on it.
    vtable = Builder.createUnionNarrowTrustedInst(
        superHomeObject, Type::createObject());
  } else if (isExpression) {
    // Untyped code uses the instances of class expressions, so let them inherit
    // from Object.prototype.
    vtable = Builder.getEmptySentinel();
  } else {
    vtable = Builder.getLiteralNull();
  }

  auto *homeObject = emitTypedClassAllocation(
      classType->getHomeObjectTypeInfo(),
      vtable,
      /* propertiesEnumerable */ false,
      isExpression);

  // Handle generic method specializations.
  // Compile each specialization and store its closure in the Variable that
  // was declared at the top of the enclosing scope.
  for (const auto &[specializedMethod, decl] :
       classType->getSpecializedMethodDecls()) {
    emitTypedClassMethodClosureStore(specializedMethod, decl);
  }

  // Store the home object in a variable so that we can reference it later,
  // e.g. when we emit method calls. Check if we already have a cached entry
  // (e.g., when recompiling a finally block) and reuse it.
  Variable *homeObjectVar;
  Variable *superConstructorVar = nullptr;
  auto existingIt = classConstructors_.find(classType);
  if (existingIt != classConstructors_.end()) {
    // Reuse existing variables from previous compilation.
    homeObjectVar = existingIt->second.homeObjectVar;
    superConstructorVar = existingIt->second.superConstructorVar;
  } else {
    // First compilation: create new variables.
    homeObjectVar = isExpression
        ? factory.homeObjectVar
        : createTypedClassVar(
              ".prototype", flowTypeToIRType(classType->getHomeObjectType()));
    if (superConstructor) {
      superConstructorVar =
          createTypedClassVar(".super", superConstructor->getType());
    }
  }
  CreateScopeInst *scope = curFunction()->curScope();
  Builder.createStoreFrameInst(scope, homeObject, homeObjectVar);
  if (superConstructor)
    Builder.createStoreFrameInst(scope, superConstructor, superConstructorVar);
  if (isExpression) {
    Builder.createStoreFrameInst(scope, consFunction, factory.constructorVar);
    Builder.createStoreFrameInst(
        scope, homeObject, factory.foreignPrototypeVar);
    Builder.createStoreFrameInst(scope, homeObject, factory.foreignParentVar);
  }

  // Check to make sure this is a valid class definition,
  // because there may have been errors.
  if (auto *createCallable =
          llvh::dyn_cast<BaseCreateCallableInst>(consFunction)) {
    auto [it, inserted] = classConstructors_.try_emplace(
        classType,
        createCallable->getFunctionCode(),
        homeObjectVar,
        isExpression ? factory.constructorVar
                     : llvh::cast<Variable>(getDeclData(decl)),
        superConstructorVar,
        isExpression,
        typedConstructorReadsArguments());
    (void)it;
    (void)inserted;
    // On recompilation, the entry already exists. Verify consistency.
    assert(
        it->second.constructorFunc == createCallable->getFunctionCode() &&
        "redefinition of constructor function");
    assert(
        it->second.homeObjectVar == homeObjectVar &&
        "redefinition with different homeObjectVar");
  }

  if (isExpression) {
    // Untyped code gets the class value, so make it the same kind of object as
    // that of an untyped class. For such a callee, 'new' does not allocate a
    // 'this', which the factory would ignore.
    Value *classValue = genBuiltinCall(
        BuiltinMethod::HermesBuiltin_functionToClass,
        {Builder.createCreateFunctionInst(scope, factory.function),
         homeObject,
         superClass ? superClass : Builder.getLiteralUndefined()});
    classValue->setType(consFunction->getType());
    Builder.createPrStoreInst(
        classValue,
        homeObject,
        classType->getHomeObjectTypeInfo()->getNumLayoutSlots(),
        Builder.getLiteralString(kw_.identConstructor->str()),
        /* nonPointer */ false);
    if (decl)
      emitStore(classValue, getDeclData(decl), true);
    // Class expressions have no static elements.
    return classValue;
  }

  // The 'prototype' property is initially set as non-configurable,
  // and we're overwriting it with our own.
  // So we can't use StoreOwnProperty here because that attempts to define a
  // configurable property.
  // TODO: Do this properly by using a new instruction for class creation.
  Builder.createStorePropertyStrictInst(
      homeObject,
      consFunction,
      Builder.getLiteralString(kw_.identPrototype->str()));

  if (Function *staticElementsCode = genFieldInitFunction(
          /* staticElements */ true, consFunction->getType())) {
    CreateFunctionInst *staticElementsFunc = Builder.createCreateFunctionInst(
        curFunction()->curScope(), staticElementsCode);
    Builder
        .createCallInst(
            staticElementsFunc,
            staticElementsCode,
            /* calleeIsAlwaysClosure */ true,
            /* env */ curFunction()->curScope(),
            /* newTarget */ Builder.getLiteralUndefined(),
            consFunction,
            /* args */ {})
        ->setType(Type::createUndefined());
  }
  return consFunction;
}

ESTreeIRGen::ClassExpressionFactory ESTreeIRGen::getClassExpressionFactory(
    Function *constructor) {
  auto *node = llvh::cast<ESTree::ClassExpressionNode>(
      curFunction()->typedClassContext.node);
  flow::ClassType *classType = curFunction()->typedClassContext.type;
  Identifier className = curFunction()->typedClassContext.name;

  auto it = classExpressionFactories_.find(classType);
  if (it != classExpressionFactories_.end())
    return it->second;

  Type homeObjectType = flowTypeToIRType(classType->getHomeObjectType());
  ClassExpressionFactory factory{};
  factory.homeObjectVar = createTypedClassVar(".prototype", homeObjectType);
  factory.constructorVar =
      createTypedClassVar(".constructor", typedClassConstructorType());
  factory.foreignPrototypeVar =
      createTypedClassVar(".foreignPrototype", Type::createAnyType());
  factory.foreignParentVar =
      createTypedClassVar(".foreignParent", homeObjectType);

  // The class has the length and the source visibility of its explicit
  // constructor.
  uint32_t length = 1;
  CustomDirectives directives{};
  if (ESTree::MethodDefinitionNode *method = semCtx_.getConstructor(node)) {
    auto *FE = llvh::cast<ESTree::FunctionExpressionNode>(method->_value);
    length = countExpectedArgumentsIncludingThis(FE);
    directives.sourceVisibility =
        FE->getSemInfo()->customDirectives.sourceVisibility;
  }
  Function *func = Builder.createFunction(
      className,
      Function::DefinitionKind::ES6BaseConstructor,
      /* strictMode */ true,
      directives,
      node->getSourceRange());
  func->setClassConstructorType(typedClassConstructorType());
  func->setExpectedParamCountIncludingThis(length);
  factory.function = func;
  classExpressionFactories_.try_emplace(classType, factory);

  // The function has no AST and needs no scope of its own, so generate it right
  // away, without a FunctionContext.
  IRBuilder::SaveRestore saveState{Builder};
  Builder.setLocation(node->getStartLoc());
  BasicBlock *entryBB = Builder.createBasicBlock(func);
  BasicBlock *foreignBB = Builder.createBasicBlock(func);
  BasicBlock *copyBB = Builder.createBasicBlock(func);
  BasicBlock *allocBB = Builder.createBasicBlock(func);

  Builder.setInsertionBlock(entryBB);
  Builder.createJSThisParam(func);
  CallInst::ArgumentList args;
  bool hasRest =
      declareForwardedParams(func, nearestConstructorType(classType), args);
  auto *scopeInst = Builder.createGetParentScopeInst(
      factory.homeObjectVar->getParent(), func->getParentScopeParam());

  // Read this first: it can run a getter, which can evaluate the class
  // expression again.
  Value *newTarget = Builder.createGetNewTargetInst(func->getNewTargetParam());
  Value *proto = Builder.createLoadPropertyInst(
      newTarget, Builder.getLiteralString(kw_.identPrototype->str()));

  // Typed code finds the methods of an instance in the slots of its parent.
  // That is the home object, unless new.target.prototype is another object:
  // untyped code extends the class or passes another new.target, or the class
  // expression was evaluated again in the same scope. Then the parent is a copy
  // of the home object that inherits from new.target.prototype. Its keys are
  // private names, which untyped code cannot find.
  auto *homeObject =
      Builder.createLoadFrameInst(scopeInst, factory.homeObjectVar);
  Builder.createCondBranchInst(
      Builder.createBinaryOperatorInst(
          proto, homeObject, ValueKind::BinaryStrictlyEqualInstKind),
      allocBB,
      foreignBB);

  Builder.setInsertionBlock(foreignBB);
  Value *foreignParent =
      Builder.createLoadFrameInst(scopeInst, factory.foreignParentVar);
  Builder.createCondBranchInst(
      Builder.createBinaryOperatorInst(
          proto,
          Builder.createLoadFrameInst(scopeInst, factory.foreignPrototypeVar),
          ValueKind::BinaryStrictlyEqualInstKind),
      allocBB,
      copyBB);

  Builder.setInsertionBlock(copyBB);
  flow::ClassType *homeType = classType->getHomeObjectTypeInfo();
  AllocTypedObjectInst::ObjectPropertyMap propMap{};
  propMap.resize(homeType->getNumLayoutSlots());
  for (const auto &entry : homeType->getFieldNameMap()) {
    const flow::ClassType::Field &method = *entry.second.getField();
    if (!method.isStoredOnObject())
      continue;
    propMap[*method.layoutSlotIR] = {
        Builder.getLiteralPrivateName(method.name),
        Builder.createPrLoadInst(
            homeObject,
            *method.layoutSlotIR,
            Builder.getLiteralString(method.name),
            flowTypeToIRType(method.type))};
  }
  Value *copy = Builder.createUnionNarrowTrustedInst(
      Builder.createAllocTypedNonEnumObjectInst(propMap, proto),
      homeObject->getType());
  Builder.createStoreFrameInst(scopeInst, proto, factory.foreignPrototypeVar);
  Builder.createStoreFrameInst(scopeInst, copy, factory.foreignParentVar);
  Builder.createBranchInst(allocBB);

  Builder.setInsertionBlock(allocBB);
  Value *instance = emitTypedInstanceAllocation(
      classType,
      Builder.createPhiInst(
          {homeObject, foreignParent, copy}, {entryBB, foreignBB, copyBB}));
  if (needsTypedConstructorCall(classType)) {
    emitForwardingConstructorCall(
        Builder.createLoadFrameInst(scopeInst, factory.constructorVar),
        constructor,
        newTarget,
        instance,
        args,
        hasRest || typedConstructorReadsArguments());
  }
  Builder.createReturnInst(instance);
  func->setReturnType(instance->getType());
  return factory;
}

void ESTreeIRGen::emitSuperClassCheck(
    Value *superClass,
    const ClassConstructorInfo &superInfo) {
  // The value of a class expression is the 'constructor' of its home object,
  // that of a declaration is in the Variable of its name.
  Value *expected;
  if (superInfo.isExpression) {
    Variable *var = superInfo.homeObjectVar;
    expected = Builder.createLoadPropertyInst(
        Builder.createLoadFrameInst(
            emitResolveScopeInstIfNeeded(var->getParent()), var),
        Builder.getLiteralString(kw_.identConstructor->str()));
  } else {
    expected = emitLoad(superInfo.constructorVar, /* inhibitThrow */ false);
  }
  Function *func = Builder.getInsertionBlock()->getParent();
  BasicBlock *throwBB = Builder.createBasicBlock(func);
  BasicBlock *nextBB = Builder.createBasicBlock(func);
  Builder.createCondBranchInst(
      Builder.createBinaryOperatorInst(
          superClass, expected, ValueKind::BinaryStrictlyEqualInstKind),
      nextBB,
      throwBB);
  Builder.setInsertionBlock(throwBB);
  Builder.createThrowTypeErrorInst(Builder.getLiteralString(
      "The superclass is not the class in the type of its variable"));
  Builder.setInsertionBlock(nextBB);
}

Variable *ESTreeIRGen::createTypedClassVar(llvh::StringRef suffix, Type type) {
  return Builder.createVariable(
      curFunction()->curScope()->getVariableScope(),
      Builder.createIdentifier(
          llvh::Twine("?") + curFunction()->typedClassContext.name.str() +
          suffix),
      type,
      /* hidden */ true);
}

bool ESTreeIRGen::typedConstructorReadsArguments() {
  const TypedClassContext &context = curFunction()->typedClassContext;
  if (ESTree::MethodDefinitionNode *method =
          semCtx_.getConstructor(context.node)) {
    sema::FunctionInfo *semInfo =
        llvh::cast<ESTree::FunctionExpressionNode>(method->_value)
            ->getSemInfo();
    return semInfo->usesArguments ||
        semInfo->containsArrowFunctionsUsingArguments;
  }
  auto it = classConstructors_.find(context.type->getSuperClassInfo());
  return it != classConstructors_.end() && it->second.readsArguments;
}

Variable *ESTreeIRGen::defineClassMemberVar(
    sema::Decl *decl,
    Identifier name,
    Type type,
    Value *init) {
  if (!decl->customData) {
    auto *var = Builder.createVariable(
        curFunction()->curScope()->getVariableScope(),
        name,
        type,
        /* hidden */ true);
    setDeclData(decl, var);
  }
  return storeClassMemberVar(decl, init);
}

Variable *ESTreeIRGen::storeClassMemberVar(sema::Decl *decl, Value *value) {
  assert(decl->customData && "class member Variable must be declared first");
  auto *var = llvh::cast<Variable>(getDeclData(decl));
  Builder.createStoreFrameInst(
      emitResolveScopeInstIfNeeded(var->getParent()), value, var);
  return var;
}

void ESTreeIRGen::declareTypedClassMemberVars(sema::Decl *classDecl) {
  flow::Type *declType = flowContext_.findDeclType(classDecl);
  auto *consType = llvh::dyn_cast_or_null<flow::ClassConstructorType>(
      declType ? declType->info : nullptr);
  // A class without a ClassConstructorType is legacy, and has no members in
  // Variables.
  if (!consType)
    return;
  flow::ClassType *classType = consType->getClassTypeInfo();

  // Closures have no representable literal default, so like object-typed
  // statics they start out uninitialized and are checked on load.
  Type closureStorageType =
      getTypeContext().unionTy(Type::createObject(), Type::createUninit());

  /// Declare the Variable backing the closure of \p method. The closure itself
  /// is stored when the class declaration is emitted.
  auto declareMethodVar = [this, closureStorageType](
                              ESTree::MethodDefinitionNode *method) {
    ESTree::IdentifierNode *id = ESTree::getPropertyIdentifier(method->_key);
    sema::Decl *decl = semCtx_.getExpressionDecl(id);
    assert(decl && "Variable-backed method must have a declaration");
    Identifier name = llvh::isa<ESTree::PrivateNameNode>(method->_key)
        ? Mod->getContext().getPrivateNameIdentifier(id->_name)
        : Identifier::getFromPointer(id->_name);
    defineClassMemberVar(
        decl, name, closureStorageType, Builder.getLiteralUninit());
  };
  auto declareFieldVar = [this](const flow::ClassType::Field &field) {
    assert(
        field.staticKeyNode &&
        "non-method Variable-backed field must be static");
    sema::Decl *decl = semCtx_.getExpressionDecl(field.staticKeyNode);
    VariableStorage storage = getTypedStorage(field.type);
    defineClassMemberVar(decl, field.name, storage.type, storage.initValue);
  };

  // Final, private and accessor methods are not stored on the home object.
  forEachVariableBackedClassMember(
      classType->getHomeObjectTypeInfo(), declareMethodVar, declareFieldVar);

  // Specializations of generic methods each get their own Variable.
  for (const auto &[specializedMethod, specializedDecl] :
       classType->getSpecializedMethodDecls()) {
    defineClassMemberVar(
        specializedDecl,
        specializedDecl->name,
        closureStorageType,
        Builder.getLiteralUninit());
  }

  // All static elements are currently Variable-backed.
  forEachVariableBackedClassMember(
      classType->getStaticObjectTypeInfo(), declareMethodVar, declareFieldVar);
}

Type ESTreeIRGen::implicitConstructorSignature(
    flow::ClassType *classType,
    flow::TypedFunctionType *superCtor) {
  TypeContext &tc = getTypeContext();
  Type thisTy = flowTypeToIRType(classType);
  Type restTy = Type::createNoType();
  llvh::SmallVector<FunctionParam, 4> params;
  if (superCtor) {
    Type superSig = flowTypeToIRType(superCtor);
    restTy = tc.getFunctionRest(superSig);
    llvh::ArrayRef<FunctionParam> superParams = tc.getFunctionParams(superSig);
    params.append(superParams.begin(), superParams.end());
  }
  return tc.createFunction(
      Type::createUndefined(),
      thisTy,
      restTy,
      params,
      /* isAsync */ false,
      /* isGenerator */ false);
}

flow::TypedFunctionType *ESTreeIRGen::nearestConstructorType(
    flow::ClassType *classType) {
  for (auto *cur = classType; cur; cur = cur->getSuperClassInfo()) {
    if (cur->getConstructorType())
      return cur->getConstructorTypeInfo();
  }
  return nullptr;
}

bool ESTreeIRGen::declareForwardedParams(
    Function *func,
    flow::TypedFunctionType *ctorType,
    CallInst::ArgumentList &args) {
  if (!ctorType)
    return false;
  // Type the parameters as emitParameters() does. A rest parameter, always the
  // last one, gets no JSDynamicParam.
  for (const flow::TypedFunctionType::Param &param : ctorType->getParams()) {
    if (param.rest)
      return true;
    // A destructured parameter has no name.
    auto *jsParam = Builder.createJSDynamicParam(
        func,
        param.name.isValid() ? param.name : genAnonymousLabelName("param"));
    Type irType = flowTypeToIRType(param.type);
    // Optional parameters can receive undefined when omitted.
    if (param.optional)
      irType = getTypeContext().unionTy(irType, Type::createUndefined());
    jsParam->setType(irType);
    args.push_back(Builder.createLoadParamInst(jsParam));
  }
  return false;
}

void ESTreeIRGen::emitForwardingConstructorCall(
    Value *callee,
    Value *target,
    Value *newTarget,
    Value *thisVal,
    const CallInst::ArgumentList &args,
    bool forwardAll) {
  if (forwardAll) {
    // The constructor takes a variable number of arguments, so forward all of
    // them, like super(...arguments). Not applyArguments: FuncSigOpts
    // recognizes only copyRestArgs as reading all arguments, and would zero a
    // known caller's extras.
    Value *allArgs = genBuiltinCall(
        BuiltinMethod::HermesBuiltin_copyRestArgs, Builder.getLiteralNumber(0));
    genBuiltinCall(
        BuiltinMethod::HermesBuiltin_applyWithNewTarget,
        {callee, allArgs, thisVal, newTarget});
    return;
  }
  Builder.createCallInst(
      callee,
      target,
      /* calleeIsAlwaysClosure */ true,
      Builder.getEmptySentinel(),
      newTarget,
      thisVal,
      args);
}

CreateFunctionInst *ESTreeIRGen::genTypedImplicitConstructor(
    const Identifier &consName,
    Value *superClass) {
  Function *func;

  // Use the compiledEntities_ cache even though we're not enqueuing a
  // function compilation (because the function is trivial).
  // This way we avoid making multiple implicit constructors for the same
  // classType, allowing us to populate the target operand of CallInsts.
  if (Value *found = findCompiledEntity(
          curFunction()->typedClassContext.node,
          ExtraKey::ImplicitClassConstructor)) {
    func = llvh::cast<Function>(found);
  } else {
    IRBuilder::SaveRestore saveState{Builder};

    // Retrieve the FunctionInfo for the implicit constructor, which must exist.
    sema::FunctionInfo *funcInfo =
        ESTree::getDecoration<ESTree::ClassLikeDecoration>(
            curFunction()->typedClassContext.node)
            ->implicitCtorFunctionInfo;
    assert(
        funcInfo &&
        "Semantic resolver failed to decorate class with implicit ctor");

    // AST Node for the superClass, null if no superclass.
    ESTree::Node *superClassNode = superClass
        ? ESTree::getSuperClass(curFunction()->typedClassContext.node)
        : nullptr;

    // Determine if the implicit constructor needs to emit a super() call.
    // This is needed only if some ancestor has an explicit constructor or
    // field initializers that must be triggered.
    bool needsSuperCall = false;
    if (superClassNode) {
      for (auto *cur =
               curFunction()->typedClassContext.type->getSuperClassInfo();
           cur;
           cur = cur->getSuperClassInfo()) {
        if (cur->getConstructorType() || classFieldInitInfo_.count(cur)) {
          needsSuperCall = true;
          break;
        }
      }
    }

    // The nearest ancestor's explicit constructor, whose parameters this one
    // takes and forwards. Null if no ancestor has one, which includes every
    // class that needs no super call.
    flow::TypedFunctionType *superCtorTypeInfo =
        nearestConstructorType(curFunction()->typedClassContext.type);
    // Untyped code can pass any number of arguments to a class expression.
    // TODO: To a class declaration too.
    bool forwardAll = llvh::isa<ESTree::ClassExpressionNode>(
                          curFunction()->typedClassContext.node) &&
        typedConstructorReadsArguments();

    func = Builder.createFunction(
        consName,
        needsSuperCall ? Function::DefinitionKind::ES6DerivedConstructor
                       : Function::DefinitionKind::ES5Function,
        true,
        funcInfo->customDirectives);
    setFunctionSignature(
        func,
        implicitConstructorSignature(
            curFunction()->typedClassContext.type, superCtorTypeInfo));
    func->setClassConstructorType(typedClassConstructorType());

    auto compileFunc = [this,
                        func,
                        funcInfo,
                        superClassNode,
                        needsSuperCall,
                        superCtorTypeInfo,
                        forwardAll,
                        typedClassContext = curFunction()->typedClassContext,
                        parentScope =
                            curFunction()->curScope()->getVariableScope()] {
      FunctionContext newFunctionContext{this, func, funcInfo};
      newFunctionContext.typedClassContext = typedClassContext;
      newFunctionContext.superClassNode_ = superClassNode;

      auto *prologueBB = Builder.createBasicBlock(func);
      Builder.setInsertionBlock(prologueBB);

      emitFunctionPrologue(
          nullptr,
          prologueBB,
          InitES5CaptureState::No,
          DoEmitDeclarations::No,
          parentScope);

      if (needsSuperCall) {
        // Generate implicit super call forwarding the parameters.
        CallInst::ArgumentList args;
        bool hasRest = declareForwardedParams(func, superCtorTypeInfo, args);
        for (Value *arg : args)
          curFunction()->jsParams.push_back(llvh::cast<Instruction>(arg));
        // Like a default derived constructor, which behaves like
        // constructor(...args) { super(...args); }, this one has length 0.
        func->setExpectedParamCountIncludingThis(1);

        // Load the super class callee and call it.
        Value *callee = emitLoadTypedSuperConstructor(superClassNode);
        Value *thisVal = curFunction()->jsParams[0];
        Value *newTarget =
            Builder.createGetNewTargetInst(func->getNewTargetParam());
        emitForwardingConstructorCall(
            callee,
            /* target */ Builder.getEmptySentinel(),
            newTarget,
            thisVal,
            args,
            hasRest || forwardAll);
      }

      emitTypedFieldInitCall(curFunction()->typedClassContext.type);

      emitFunctionEpilogue(Builder.getLiteralUndefined());
    };
    enqueueCompilation(
        curFunction()->typedClassContext.node,
        ExtraKey::ImplicitClassConstructor,
        func,
        compileFunc);
  }

  return Builder.createCreateFunctionInst(curFunction()->curScope(), func);
}

Value *ESTreeIRGen::emitTypedInstanceAllocation(
    flow::ClassType *classType,
    Value *homeObject) {
  if (!flowContext_.derivesFromArrayClass(classType)) {
    return emitTypedClassAllocation(
        classType, homeObject, /* propertiesEnumerable */ true);
  }
  // Instances of Array<T> and of its subclasses are fast arrays. The
  // FlowChecker rejects such classes with stored fields, so there is nothing to
  // allocate besides the array. Narrow the allocation to the class's lowered
  // type, as genFastArrayFromElements does.
  assert(
      classType->getNumLayoutSlots() == 0 &&
      "a class deriving from Array cannot have stored fields");
  assert(
      (!flowContext_.isArrayClassType(classType) ||
       (!classType->getConstructorType() && !classType->getSuperClass() &&
        !classFieldInitInfo_.count(classType))) &&
      "Array<T> must not need a constructor call");
  return Builder.createUnionNarrowTrustedInst(
      Builder.createAllocFastArrayInst(Builder.getLiteralNumber(0), homeObject),
      flowTypeToIRType(classType));
}

Value *ESTreeIRGen::emitTypedClassAllocation(
    flow::ClassType *classType,
    Value *parent,
    bool propertiesEnumerable,
    bool ofClassExpression) {
  assert(parent && "parent must be specified");
  // TODO: should create a sealed object, etc.
  AllocTypedObjectInst::ObjectPropertyMap propMap{};

  // Number of layout slots, which includes both public and private fields.
  // Variable-backed methods don't get layout slots, so use
  // getNumLayoutSlots() instead of getFieldNameMap().size().
  size_t numFields = classType->getNumLayoutSlots();
  propMap.resize(numFields);
  auto addField = [this, &propMap, classType, parent, ofClassExpression](
                      const flow::ClassType::FieldLookupEntry &entry) {
    const flow::ClassType::Field &field = *entry.getField();

    if (!field.isStoredOnObject())
      return;

    // Verify that each layout slot is filled exactly once.
    assert(
        (!field.layoutSlotIR.hasValue() ||
         propMap[*field.layoutSlotIR].first == nullptr) &&
        "every layout slot must be filled exactly once");

    Literal *name = field.isPrivate
        ? Builder.getLiteralPrivateName(field.name)
        : static_cast<Literal *>(Builder.getLiteralString(field.name));

    if (field.isMethod()) {
      if (entry.classType == classType) {
        // Create the code for the method.
        auto *FE =
            llvh::cast<ESTree::FunctionExpressionNode>(field.method->_value);
        Value *function = ofClassExpression
            ? genFunctionExpression(
                  FE,
                  field.name,
                  /* superClassNode */ nullptr,
                  Function::DefinitionKind::ES6Method,
                  /* homeObject */ nullptr,
                  field.method)
            : genFunctionExpression(FE, field.name);
        propMap[*field.layoutSlotIR] = {name, function};
        if (auto *CFI = llvh::dyn_cast<CreateFunctionInst>(function)) {
          // If this field represents a non-overridden method, record the
          // IR function so we can populate the target of calls.
          if (!field.overridden) {
            auto [it, success] = nonOverriddenMethods_.try_emplace(
                &field, CFI->getFunctionCode());
            (void)it;
            (void)success;
            // On recompilation (e.g., finally blocks), the entry may already
            // exist. Verify it has the same Function.
            assert(
                (success || it->second == CFI->getFunctionCode()) &&
                "Method already emitted with different function");
          }
        }
      } else {
        assert(parent && "inherited field without parent ClassType");
        // Method is inherited. Read it from the parent.
        propMap[*field.layoutSlotIR] = {
            name,
            Builder.createPrLoadInst(
                parent,
                *field.layoutSlotIR,
                name,
                flowTypeToIRType(field.type))};
      }
    } else {
      // Class element is a field.
      // Types without a representable literal default (object types and symbol)
      // are stored uninitialized and IDZ-checked on load.
      Type irType = flowTypeToIRType(field.type);
      Value *initValue = getTypeContext().isIDZType(irType)
          ? Builder.getLiteralUninit()
          : getDefaultInitValue(field.type);
      propMap[*field.layoutSlotIR] = {name, initValue};
    }
  };

  // Generate code for each field, place it in the propMap.
  for (const auto &it : classType->getFieldNameMap()) {
    flow::ClassType::FieldLookupEntry entry = it.second;
    addField(entry);
  }
  // Private fields aren't in fieldNameMap_, so iterate over superclasses to
  // find them. Variable-backed private methods are ignored by addField.
  for (auto *cur = classType; cur; cur = cur->getSuperClassInfo()) {
    for (const auto &[name, idx] : cur->getPrivateFieldNameMap()) {
      flow::ClassType::FieldLookupEntry entry{cur, idx};
      addField(entry);
    }
  }

  if (ofClassExpression) {
    propMap.emplace_back(
        Builder.getLiteralString(kw_.identConstructor->str()),
        Builder.getLiteralUndefined());
  }

  Value *obj = propertiesEnumerable
      ? static_cast<Value *>(
            Builder.createAllocTypedObjectInst(propMap, parent))
      : static_cast<Value *>(
            Builder.createAllocTypedNonEnumObjectInst(propMap, parent));
  // The allocation instruction's inherent type is the generic `object`. Narrow
  // it (trusted -- we just built it, no runtime check) to the class instance
  // type so the home object, static object, and real instances all carry their
  // refined ClassInstance type. This makes the home-object StoreFrame
  // type-check and turns the redundant object->instance casts at `new` sites
  // into no-ops.
  return Builder.createUnionNarrowTrustedInst(obj, flowTypeToIRType(classType));
}

bool ESTreeIRGen::hasDefaultInitValue(flow::Type *type) {
  // A native function is a pointer in a number, so its IR type does not tell.
  if (llvh::isa<flow::NativeFunctionType>(type->info))
    return false;
  if (auto *unionType = llvh::dyn_cast<flow::UnionType>(type->info)) {
    return llvh::any_of(unionType->getTypes(), [this](flow::Type *arm) {
      return hasDefaultInitValue(arm);
    });
  }
  // The type 'empty' lowers to NoType, which is IDZ.
  return !getTypeContext().isIDZType(flowTypeToIRType(type));
}

Value *ESTreeIRGen::getDefaultInitValue(flow::Type *type) {
  switch (type->info->getKind()) {
    case flow::TypeKind::Void:
      return Builder.getLiteralUndefined();
    case flow::TypeKind::Null:
      return Builder.getLiteralNull();
    case flow::TypeKind::Boolean:
      return Builder.getLiteralBool(false);
    case flow::TypeKind::String:
      return Builder.getLiteralString("");
    case flow::TypeKind::StringLiteral:
      return Builder.getLiteralString(
          Identifier::getFromPointer(
              llvh::cast<flow::StringLiteralType>(type->info)->getValue()));
    case flow::TypeKind::NumberLiteral:
      return Builder.getLiteralNumber(
          llvh::cast<flow::NumberLiteralType>(type->info)->getValue());
    case flow::TypeKind::BooleanLiteral:
      return Builder.getLiteralBool(
          llvh::cast<flow::BooleanLiteralType>(type->info)->getValue());
    case flow::TypeKind::CPtr:
    case flow::TypeKind::Number:
    case flow::TypeKind::Int32:
    case flow::TypeKind::UInt32:
      return Builder.getLiteralPositiveZero();
    case flow::TypeKind::BigInt:
      return Builder.getLiteralBigInt(
          Mod->getContext().getIdentifier("0").getUnderlyingPointer());
    case flow::TypeKind::Symbol:
    case flow::TypeKind::Any:
    case flow::TypeKind::Mixed:
      return Builder.getLiteralUndefined();
    case flow::TypeKind::Union: {
      for (auto *arm : llvh::cast<flow::UnionType>(type->info)->getTypes()) {
        if (hasDefaultInitValue(arm))
          return getDefaultInitValue(arm);
      }
      return Builder.getLiteralPositiveZero();
    }
    case flow::TypeKind::TypedFunction:
    case flow::TypeKind::NativeFunction:
    case flow::TypeKind::UntypedFunction:
    case flow::TypeKind::Class:
    case flow::TypeKind::ClassConstructor:
    case flow::TypeKind::Tuple:
    case flow::TypeKind::ExactObject:
      return Builder.getLiteralPositiveZero();
    case flow::TypeKind::Empty:
      // 'empty' has no values, so it has no default. Its IR type, NoType, is
      // IDZ, so the callers never ask for one.
    case flow::TypeKind::Generic:
    case flow::TypeKind::InferencePlaceholder:
    case flow::TypeKind::InferencePlaceholderArray:
      hermes_fatal("invalid typekind");
  }
  llvm_unreachable("all cases handled");
}

ESTreeIRGen::VariableStorage ESTreeIRGen::getTypedStorage(flow::Type *type) {
  TypeContext &tc = getTypeContext();
  Type irType = flowTypeToIRType(type);
  if (!hasDefaultInitValue(type))
    return {
        Builder.getLiteralUninit(), tc.unionTy(irType, Type::createUninit())};
  Value *initValue = getDefaultInitValue(type);
  // Integers have a default value, and so has every union with them.
  if (integerKindOf(type))
    return {toRaw(initValue), tc.numberToBits32(irType)};
  return {initValue, irType};
}

ESTreeIRGen::VariableStorage ESTreeIRGen::getVariableStorage(
    sema::Decl *decl,
    bool tdz) {
  if (decl->kind == sema::Decl::Kind::TypedBuiltin)
    return {
        Builder.getLiteralUninit(),
        getTypeContext().unionTy(
            getAssignedVariableType(decl), Type::createUninit())};
  flow::Type *type = flowContext_.findDeclType(decl);
  assert(!(tdz && type) && "typed mode has no TDZ");
  if (type)
    return getTypedStorage(type);
  if (tdz)
    return {
        Builder.getLiteralEmpty(),
        getTypeContext().unionTy(Type::createAnyType(), Type::createEmpty())};
  return {Builder.getLiteralUndefined(), Type::createAnyType()};
}

Type ESTreeIRGen::getAssignedVariableType(sema::Decl *decl) {
  // The body of a builtin is not type checked, so its closure is untyped,
  // although its declaration has a type.
  if (decl->kind == sema::Decl::Kind::TypedBuiltin)
    return Type::createObject();
  flow::Type *type = flowContext_.findDeclType(decl);
  return type ? rawTypeOf(type) : Type::createAnyType();
}

} // namespace irgen
} // namespace hermes
