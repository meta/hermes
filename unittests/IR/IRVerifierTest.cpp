/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/IRVerifier.h"
#include "hermes/AST/Context.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Utils/Dumper.h"

#include "gtest/gtest.h"

using llvh::errs;

using namespace hermes;

namespace {

// The verifier is only enabled if HERMES_SLOW_DEBUG is enabled
#ifdef HERMES_SLOW_DEBUG

TEST(IRVerifierTest, BasicBlockTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "forEach", Function::DefinitionKind::ES5Function, true);
  auto Arg1 = Builder.createJSDynamicParam(F, "num");
  auto Arg2 = Builder.createJSDynamicParam(F, "value");

  auto Entry = Builder.createBasicBlock(F);
  auto Loop = Builder.createBasicBlock(F);
  auto Body = Builder.createBasicBlock(F);
  auto Exit = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(Entry);
  Builder.createBranchInst(Loop);

  Builder.setInsertionBlock(Loop);
  Builder.createCondBranchInst(Arg1, Body, Exit);

  Builder.setInsertionBlock(Body);
  Builder.createBranchInst(Loop);

  Builder.setInsertionBlock(Exit);
  Builder.createReturnInst(Arg2);

  // So far so good, this will pass
  EXPECT_TRUE(verifyModule(M));

  auto Bad = Builder.createBasicBlock(F);
  Builder.setInsertionBlock(Bad);
  Builder.createReturnInst(Arg2);

  // A dead basic block was added, and hence will fail to verify
  EXPECT_FALSE(verifyModule(M, &errs(), VerificationMode::IR_OPTIMIZED));
}

TEST(IRVerifierTest, ReturnInstTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testReturn", Function::DefinitionKind::ES5Function, true);
  auto Arg1 = Builder.createJSDynamicParam(F, "num");
  Arg1->setType(Type::createNumber());

  auto Body = Builder.createBasicBlock(F);
  Builder.setInsertionBlock(Body);
  Builder.createReturnInst(Arg1);

  // Everything should pass so far
  EXPECT_TRUE(verifyModule(M));

  Builder.createReturnInst(Arg1);
  // This will also fail as there are now multiple return instrs in the BB
  EXPECT_FALSE(verifyModule(M));
}

TEST(IRVerifierTest, BranchInstTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testBranch", Function::DefinitionKind::ES5Function, true);

  auto BB1 = Builder.createBasicBlock(F);
  auto BB2 = Builder.createBasicBlock(F);
  auto BB3 = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(BB1);
  Builder.createBranchInst(BB2);

  Builder.setInsertionBlock(BB2);
  Builder.createBranchInst(BB3);

  Builder.setInsertionBlock(BB3);
  Builder.createBranchInst(BB2);

  // Everything should pass
  EXPECT_TRUE(verifyModule(M));

  Builder.createBranchInst(BB2);

  // This will fail as there are now multple branch instrs in the same BB
  EXPECT_FALSE(verifyModule(M));
}

TEST(IRVerifierTest, DominanceTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testBranch", Function::DefinitionKind::ES5Function, true);
  auto Arg1 = Builder.createJSDynamicParam(F, "num");

  auto Body = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(Body);
  auto AsString = Builder.createAddEmptyStringInst(Arg1);
  AsString->setType(Type::createString());
  Builder.createReturnInst(AsString);

  // This tries to verify that if an instruction A is an operand of another
  // instruction B, A should dominate B.
  EXPECT_TRUE(verifyModule(M, &errs()));
}

TEST(IRVerifierTest, TryStructureTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testBranch", Function::DefinitionKind::ES5Function, true);

  auto entry = Builder.createBasicBlock(F);
  // This BB will be reachable from both outside of a try and inside of a try.
  auto illegalBB = Builder.createBasicBlock(F);
  auto tryStartBB = Builder.createBasicBlock(F);
  auto tryBodyBB = Builder.createBasicBlock(F);
  auto catchBB = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(entry);
  // Here we reach illegalBB from outside a try.
  Builder.createCondBranchInst(
      Builder.getLiteralBool(true), tryStartBB, illegalBB);

  Builder.setInsertionBlock(tryStartBB);
  Builder.createTryStartInst(tryBodyBB, catchBB);

  // Here we reach illegalBB from inside a try.
  Builder.setInsertionBlock(tryBodyBB);
  Builder.createBranchInst(illegalBB);

  Builder.setInsertionBlock(catchBB);
  Builder.createReturnInst(Builder.getLiteralUndefined());

  Builder.setInsertionBlock(illegalBB);
  Builder.createReturnInst(Builder.getLiteralUndefined());

  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

/// An error in a function that is left out of dumps is reported like any other,
/// with the numbers that a dump of the function would have.
TEST(IRVerifierTest, ErrorInFunctionThatIsNotDumped) {
  for (bool exclude : {false, true}) {
    CodeGenerationSettings settings;
    if (exclude)
      settings.noDumpFunctions.insert("bad");
    else
      settings.dumpFunctions.insert("good");
    auto Ctx = std::make_shared<Context>(std::move(settings));
    Module M{Ctx};
    IRBuilder builder(&M);

    Function *good = builder.createFunction(
        "good", Function::DefinitionKind::ES5Function, true);
    builder.setInsertionBlock(builder.createBasicBlock(good));
    builder.createReturnInst(builder.getLiteralUndefined());

    Function *bad = builder.createFunction(
        "bad", Function::DefinitionKind::ES5Function, true);
    BasicBlock *entry = builder.createBasicBlock(bad);
    BasicBlock *next = builder.createBasicBlock(bad);
    builder.setInsertionBlock(entry);
    AllocStackInst *loc =
        builder.createAllocStackInst("x", Type::createNumber());
    builder.createBranchInst(next);
    builder.setInsertionBlock(next);
    // %2 is the load, and %3 stores a string into a location for numbers.
    builder.createLoadStackInst(loc);
    builder.createStoreStackInst(builder.getLiteralString("a"), loc);
    builder.createReturnInst(builder.getLiteralUndefined());

    std::string out;
    llvh::raw_string_ostream os(out);
    EXPECT_FALSE(verifyModule(M, &os));
    os.flush();
    llvh::StringRef text = out;
    EXPECT_TRUE(text.contains("function good("));
    EXPECT_FALSE(text.contains("function bad("));
    EXPECT_TRUE(text.contains("in function \"bad\" in %BB1, %3")) << out;
  }
}

/// \return the signature (this: \p thisTy, \p params) => \p ret. \p thisTy is
/// NoType when absent.
static Type createSignature(
    TypeContext &tc,
    Type ret,
    Type thisTy,
    llvh::ArrayRef<FunctionParam> params) {
  return tc.createFunction(
      ret, thisTy, Type::createNoType(), params, false, false);
}

/// Create a function whose code has signature \p sig and whose return type
/// starts at \p sig's, as IRGen creates a typed function.
static NormalFunction *createTypedFunction(IRBuilder &builder, Type sig) {
  TypeContext &tc = builder.getModule()->getTypeContext();
  NormalFunction *F =
      builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  F->setType(tc.createFunctionCode(sig));
  F->setReturnType(tc.getFunctionReturn(sig));
  return F;
}

/// Give \p F a body that returns parameter \p P, if not null, or undefined.
static void addBody(IRBuilder &builder, Function *F, JSDynamicParam *P) {
  builder.setInsertionBlock(builder.createBasicBlock(F));
  if (P)
    builder.createReturnInst(builder.createLoadParamInst(P));
  else
    builder.createReturnInst(builder.getLiteralUndefined());
}

TEST(IRVerifierTest, FunctionTypeIsNotPlainFunctionCode) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  NormalFunction *F =
      builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  addBody(builder, F, nullptr);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  F->setType(Type::createFunctionCode());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, MoreParamsThanSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(
          tc,
          Type::createAnyType(),
          Type::createNoType(),
          {{Type::createNumber().getRawId(), false}}));
  builder.createJSThisParam(F);
  builder.createJSDynamicParam(F, "x")->setType(Type::createNumber());
  addBody(builder, F, nullptr);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  builder.createJSDynamicParam(F, "y");
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, UsedParamOutsideSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(
          tc,
          Type::createAnyType(),
          Type::createNoType(),
          {{Type::createNumber().getRawId(), false}}));
  builder.createJSThisParam(F);
  JSDynamicParam *x = builder.createJSDynamicParam(F, "x");
  x->setType(Type::createNumber());
  addBody(builder, F, x);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  x->setType(Type::createString());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, OptionalParamAllowsUndefined) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(
          tc,
          Type::createAnyType(),
          Type::createNoType(),
          {{Type::createNumber().getRawId(), true}}));
  builder.createJSThisParam(F);
  JSDynamicParam *x = builder.createJSDynamicParam(F, "x");
  x->setType(tc.unionTy(Type::createUndefined(), Type::createNumber()));
  addBody(builder, F, x);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  x->setType(tc.unionTy(Type::createUndefined(), Type::createString()));
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, UnusedParamExemptFromSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(
          tc,
          Type::createAnyType(),
          Type::createNoType(),
          {{Type::createNumber().getRawId(), false}}));
  builder.createJSThisParam(F);
  builder.createJSDynamicParam(F, "x")->setType(Type::createString());
  addBody(builder, F, nullptr);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, UsedThisOutsideSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(tc, Type::createAnyType(), Type::createNumber(), {}));
  JSDynamicParam *thisParam = builder.createJSThisParam(F);
  thisParam->setType(Type::createNumber());
  addBody(builder, F, thisParam);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  thisParam->setType(Type::createString());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, ReturnTypeOutsideSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(tc, Type::createNumber(), Type::createNoType(), {}));
  // A body that never returns, so no returned value constrains the return
  // type.
  builder.setInsertionBlock(builder.createBasicBlock(F));
  builder.createUnreachableInst();
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  F->setReturnType(Type::createNoType());
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  F->setReturnType(Type::createString());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, ReturnedValueDisjointFromReturnType) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *F = createTypedFunction(
      builder,
      createSignature(
          tc,
          Type::createUndefined(),
          Type::createNoType(),
          {{Type::createAnyType().getRawId(), false}}));
  builder.createJSThisParam(F);
  JSDynamicParam *x = builder.createJSDynamicParam(F, "x");
  builder.setInsertionBlock(builder.createBasicBlock(F));
  LoadParamInst *value = builder.createLoadParamInst(x);
  builder.createReturnInst(value);
  // An `any` value overlaps the return type `undefined`.
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  value->setType(Type::createObject());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, CreateFunctionInstOutsideSignature) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  NormalFunction *K = createTypedFunction(
      builder,
      createSignature(tc, Type::createAnyType(), Type::createNoType(), {}));
  addBody(builder, K, nullptr);

  Function *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *closure = builder.createCreateFunctionInst(scope, K);
  builder.createReturnInst(closure);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  closure->setType(Type::createObject());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

TEST(IRVerifierTest, CreateClassInstOutsideCodeType) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  NormalFunction *K = builder.createFunction(
      "K", Function::DefinitionKind::ES6BaseConstructor, true);
  addBody(builder, K, nullptr);

  Function *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *homeObject =
      builder.createAllocStackInst("homeObject", Type::createObject());
  auto *cls = builder.createCreateClassInst(
      scope, K, builder.getEmptySentinel(), homeObject);
  builder.createReturnInst(cls);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  cls->setType(Type::createObject());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

// The closure of a function marked as a class constructor is within the class
// constructor type, not the function's signature (DS8, FC5).
TEST(IRVerifierTest, ClosureOfMarkedFunctionWithinClassConstructor) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  Type cls =
      tc.createClassInstance(Type::createNoType(), Ctx->getIdentifier("C"), {});
  Type sig = createSignature(tc, Type::createUndefined(), cls, {});
  NormalFunction *K = createTypedFunction(builder, sig);
  K->setClassConstructorType(tc.createClassConstructor(cls));
  addBody(builder, K, nullptr);

  Function *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *closure = builder.createCreateFunctionInst(scope, K);
  builder.createReturnInst(closure);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  closure->setType(sig);
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

// Only the closures of a function marked as C's constructor are within
// classConstructor(C): the closure of an unmarked function is not (DS8, FC5).
TEST(IRVerifierTest, ClosureOfUnmarkedFunctionNotClassConstructor) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  Type cls =
      tc.createClassInstance(Type::createNoType(), Ctx->getIdentifier("C"), {});
  NormalFunction *K = createTypedFunction(
      builder, createSignature(tc, Type::createUndefined(), cls, {}));
  addBody(builder, K, nullptr);

  Function *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *closure = builder.createCreateFunctionInst(scope, K);
  builder.createReturnInst(closure);
  EXPECT_TRUE(verifyModule(M, &llvh::nulls()));

  closure->setType(tc.createClassConstructor(cls));
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

// A function can be marked only with a class constructor type: a mark of any
// other kind fails, even where its closure is typed by the mark, as
// CreateFunctionInst types it, which FC5 alone accepts (DS8).
TEST(IRVerifierTest, ClassConstructorMarkIsClassConstructor) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  Type cls =
      tc.createClassInstance(Type::createNoType(), Ctx->getIdentifier("C"), {});
  NormalFunction *K = createTypedFunction(
      builder, createSignature(tc, Type::createUndefined(), cls, {}));
  K->setClassConstructorType(Type::createNumber());
  addBody(builder, K, nullptr);

  Function *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *closure = builder.createCreateFunctionInst(scope, K);
  builder.createReturnInst(closure);
  ASSERT_EQ(closure->getType(), Type::createNumber());
  EXPECT_FALSE(verifyModule(M, &llvh::nulls()));
}

/// Nothing at run time can tell an integer from another number, so a cast
/// cannot ask for one.
TEST(IRVerifierTest, CheckedTypeCastToInteger) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder builder(&M);
  auto *F = builder.createFunction(
      "cast", Function::DefinitionKind::ES5Function, true);
  auto *P = builder.createJSDynamicParam(F, "x");
  builder.setInsertionBlock(builder.createBasicBlock(F));
  auto *value = builder.createLoadParamInst(P);

  // \return whether the verifier accepts a cast to \p specified whose own type
  // has been inferred as \p result.
  auto isValidCast = [&](Type specified, Type result) {
    auto *cast = builder.createCheckedTypeCastInst(value, specified);
    cast->setType(result);
    auto *ret = builder.createReturnInst(cast);
    bool isValid = verifyModule(M, &llvh::nulls());
    ret->eraseFromParent();
    cast->eraseFromParent();
    return isValid;
  };

  TypeContext &tc = M.getTypeContext();
  const Type number = Type::createNumber();
  const Type int32 = Type::createInt32();
  const Type undefined = Type::createUndefined();
  const Type undefinedOrUint32 = tc.unionTy(undefined, Type::createUint32());
  const Type undefinedOrNumber = tc.unionTy(undefined, number);

  EXPECT_FALSE(isValidCast(int32, int32));
  EXPECT_FALSE(isValidCast(undefinedOrUint32, undefinedOrUint32));
  // Even if the result is known to be no number.
  EXPECT_FALSE(isValidCast(undefinedOrUint32, undefined));

  EXPECT_TRUE(isValidCast(undefinedOrNumber, undefinedOrNumber));
  EXPECT_TRUE(isValidCast(Type::createString(), Type::createString()));
  // The type of the input can narrow that of the result to an integer.
  EXPECT_TRUE(isValidCast(number, Type::createUInt31()));
}

#endif // HERMES_SLOW_DEBUG

} // end anonymous namespace
