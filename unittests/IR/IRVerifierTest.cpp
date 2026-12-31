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

#include "llvh/Support/raw_ostream.h"

#include <string>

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

/// Print \p t for a failure message.
std::string typeStr(const TypeContext &tc, Type t) {
  std::string s;
  llvh::raw_string_ostream os(s);
  os << tc.fmt(t);
  return os.str();
}

/// A module with one function, for tests of raw integers. Each test adds the
/// instructions that it is about, and then calls isValid() once.
class RawIntegersModule {
  /// The context of the module.
  std::shared_ptr<Context> context_ = std::make_shared<Context>();

 public:
  /// The module.
  Module M{context_};
  /// Adds instructions to the function.
  IRBuilder builder{&M};
  /// The types of the module.
  TypeContext &tc = M.getTypeContext();

  /// Types for tables of test cases, which refer to them by name.
  Type bits32 = Type::createBits32();
  Type number = Type::createNumber();
  Type int32 = Type::createInt32();
  Type uint32 = Type::createUint32();
  Type uint31 = Type::createUInt31();
  Type string = Type::createString();
  Type null = Type::createNull();
  Type object = Type::createObject();
  Type any = Type::createAnyType();
  Type bitsOrString = tc.unionTy(bits32, string);
  Type bitsOrNull = tc.unionTy(bits32, null);
  Type numberOrString = tc.unionTy(number, string);
  Type uint32OrString = tc.unionTy(uint32, string);

  /// The function.
  Function *F;
  /// The scope with the variables of the function.
  CreateScopeInst *scope;

  RawIntegersModule() {
    M.setHasRawIntegers(true);
    F = builder.createFunction(
        "f", Function::DefinitionKind::ES5Function, true);
    builder.setInsertionBlock(builder.createBasicBlock(F));
    scope = builder.createCreateScopeInst(
        builder.createVariableScope(nullptr), builder.getEmptySentinel());
  }

  /// \return a value of type \p t.
  Value *value(Type t) {
    return builder.createUnionNarrowTrustedInst(
        builder.getLiteralUndefined(), t);
  }

  /// End the current block with a branch to a new one, and add instructions
  /// there.
  /// \return the new block.
  BasicBlock *nextBlock() {
    BasicBlock *next = builder.createBasicBlock(F);
    builder.createBranchInst(next);
    builder.setInsertionBlock(next);
    return next;
  }

  /// \return a new block that ends the function, without a branch to it.
  BasicBlock *returnBlock() {
    BasicBlock *old = builder.getInsertionBlock();
    BasicBlock *block = builder.createBasicBlock(F);
    builder.setInsertionBlock(block);
    builder.createReturnInst(builder.getLiteralUndefined());
    builder.setInsertionBlock(old);
    return block;
  }

  /// End the current block if it is not complete.
  /// \return whether the verifier accepts the module. It must say the same in
  ///   every mode.
  bool isValid() {
    if (!builder.getInsertionBlock()->getTerminator())
      builder.createReturnInst(builder.getLiteralUndefined());
    bool valid = verifyModule(M, &llvh::nulls(), VerificationMode::IR_VALID);
    for (VerificationMode mode :
         {VerificationMode::IR_OPTIMIZED, VerificationMode::IR_LOWERED})
      EXPECT_EQ(verifyModule(M, &llvh::nulls(), mode), valid);
    return valid;
  }
};

/// One of the types of a RawIntegersModule.
using RawIntegersType = Type RawIntegersModule::*;

/// Instructions that use a value, with a name for failure messages.
struct RawIntegersUser {
  const char *name;
  /// Add the instructions, which use \p V.
  void (*add)(RawIntegersModule &RM, Value *V);
};

/// \return whether the verifier accepts \p user with a value of type \p t.
/// \param createdWith the type of the value that the instruction is created
///   with. Some constructors check it.
bool acceptsOperand(
    const RawIntegersUser &user,
    RawIntegersType createdWith,
    RawIntegersType t) {
  RawIntegersModule RM;
  Value *old = RM.value(RM.*createdWith);
  Value *V = RM.value(RM.*t);
  user.add(RM, old);
  old->replaceAllUsesWith(V);
  return RM.isValid();
}

/// The instructions that take a raw integer, and a union with one.
TEST(IRVerifierTest, RawIntegerOperandsPlainOrUnion) {
  const RawIntegersUser users[] = {
      {"PhiInst",
       [](RawIntegersModule &RM, Value *V) {
         BasicBlock *entry = RM.builder.getInsertionBlock();
         RM.nextBlock();
         RM.builder.createPhiInst({V}, {entry})->setType(V->getType());
       }},
      {"MovInst",
       [](RawIntegersModule &RM, Value *V) { RM.builder.createMovInst(V); }},
      {"ImplicitMovInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createImplicitMovInst(V);
       }},
      {"LoadFrameInst and StoreFrameInst",
       [](RawIntegersModule &RM, Value *V) {
         auto *var = RM.builder.createVariable(
             RM.scope->getVariableScope(), "v", V->getType(), false);
         RM.builder.createStoreFrameInst(RM.scope, V, var);
         RM.builder.createLoadFrameInst(RM.scope, var);
       }},
      {"LoadStackInst and StoreStackInst",
       [](RawIntegersModule &RM, Value *V) {
         auto *slot = RM.builder.createAllocStackInst("s", V->getType());
         RM.builder.createStoreStackInst(V, slot);
         RM.builder.createLoadStackInst(slot);
       }},
      {"CheckedTypeCastInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createCheckedTypeCastInst(V, Type::createBits32());
       }},
      {"ThrowIfInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createThrowIfInst(V, Type::createEmpty());
       }},
      {"UnionNarrowTrustedInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createUnionNarrowTrustedInst(V, Type::createBits32());
       }},
      {"TypeOfInst",
       [](RawIntegersModule &RM, Value *V) { RM.builder.createTypeOfInst(V); }},
      {"TypeOfIsInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createTypeOfIsInst(
             V,
             RM.builder.getLiteralTypeOfIsTypes(
                 TypeOfIsTypes{}.withNumber(true)));
       }},
      {"SBitsToNumberInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createSBitsToNumber(V);
       }},
      {"UBitsToNumberInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createUBitsToNumber(V);
       }},
      {"comparisons with null and undefined",
       [](RawIntegersModule &RM, Value *V) {
         for (ValueKind kind :
              {ValueKind::BinaryEqualInstKind,
               ValueKind::BinaryNotEqualInstKind,
               ValueKind::BinaryStrictlyEqualInstKind,
               ValueKind::BinaryStrictlyNotEqualInstKind}) {
           RM.builder.createBinaryOperatorInst(
               V, RM.builder.getLiteralNull(), kind);
           RM.builder.createBinaryOperatorInst(
               RM.builder.getLiteralUndefined(), V, kind);
           // The type decides, and not the literal.
           RM.builder.createBinaryOperatorInst(
               V, RM.value(Type::createNullOrUndef()), kind);
         }
       }},
      {"LIRSpillMovInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createLIRSpillMovInst(llvh::cast<Instruction>(V));
       }},
      {"HBCCmpBrTypeOfIsInst",
       [](RawIntegersModule &RM, Value *V) {
         auto *trueDest = RM.returnBlock();
         RM.builder.createHBCCmpBrTypeOfIsInst(
             V,
             RM.builder.getLiteralTypeOfIsTypes(
                 TypeOfIsTypes{}.withNumber(true)),
             trueDest,
             RM.returnBlock());
       }},
      {"branches on comparisons with null and undefined",
       [](RawIntegersModule &RM, Value *V) {
         for (ValueKind kind :
              {ValueKind::CmpBrEqualInstKind,
               ValueKind::CmpBrNotEqualInstKind,
               ValueKind::CmpBrStrictlyEqualInstKind,
               ValueKind::CmpBrStrictlyNotEqualInstKind}) {
           for (bool isLeft : {true, false}) {
             Value *other = RM.builder.getLiteralNull();
             auto *trueDest = RM.returnBlock();
             auto *falseDest = RM.builder.createBasicBlock(RM.F);
             RM.builder.createHBCCompareBranchInst(
                 isLeft ? V : other,
                 isLeft ? other : V,
                 kind,
                 trueDest,
                 falseDest);
             RM.builder.setInsertionBlock(falseDest);
           }
         }
       }},
      {"value and result of the builtin checkedTypeCast",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder
             .createCallBuiltinInst(
                 BuiltinMethod::HermesBuiltin_checkedTypeCast,
                 {V, RM.builder.getLiteralNumber(1)})
             ->setType(V->getType());
       }},
  };
  for (const RawIntegersUser &user : users) {
    for (RawIntegersType t :
         {&RawIntegersModule::bits32, &RawIntegersModule::bitsOrString}) {
      RawIntegersModule RM;
      user.add(RM, RM.value(RM.*t));
      EXPECT_TRUE(RM.isValid())
          << user.name << " of type " << typeStr(RM.tc, RM.*t);
    }
  }
  RawIntegersModule RM;
  auto *load =
      RM.builder.createLIRLoadConstInst(RM.builder.getLiteralBits32(5));
  EXPECT_EQ(load->getType(), RM.bits32);
  EXPECT_TRUE(RM.isValid());
}

/// The operands that take a raw integer, but no union with one.
TEST(IRVerifierTest, RawIntegerOperandsPlain) {
  const RawIntegersUser users[] = {
      {"left operand of BitsBinaryInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createBitsBinaryInst(
             ValueKind::BAddInstKind, V, RM.builder.getLiteralBits32(1));
       }},
      {"right operand of BitsBinaryInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createBitsBinaryInst(
             ValueKind::BShlInstKind, RM.builder.getLiteralBits32(1), V);
       }},
      {"dividend of UModInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createBitsBinaryInst(
             ValueKind::UModInstKind, V, RM.builder.getLiteralBits32(7));
       }},
      {"left operand of BitsCompareInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createBitsCompareInst(
             ValueKind::SLessInstKind, V, RM.builder.getLiteralBits32(1));
       }},
      {"right operand of BitsCompareInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createBitsCompareInst(
             ValueKind::BEqInstKind, RM.builder.getLiteralBits32(1), V);
       }},
      {"left operand of HBCBitsCompareBranchInst",
       [](RawIntegersModule &RM, Value *V) {
         auto *trueDest = RM.returnBlock();
         RM.builder.createHBCBitsCompareBranchInst(
             ValueKind::HBCBitsCmpBrEqInstKind,
             V,
             RM.builder.getLiteralBits32(1),
             trueDest,
             RM.returnBlock());
       }},
      {"right operand of HBCBitsCompareBranchInst",
       [](RawIntegersModule &RM, Value *V) {
         auto *trueDest = RM.returnBlock();
         RM.builder.createHBCBitsCompareBranchInst(
             ValueKind::HBCBitsCmpBrULessInstKind,
             RM.builder.getLiteralBits32(1),
             V,
             trueDest,
             RM.returnBlock());
       }},
      {"LIRBitsToUnionInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createLIRBitsToUnionInst(
             V, RM.tc.unionTy(Type::createBits32(), Type::createString()));
       }},
      {"index of FastArrayLoadInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createFastArrayLoadInst(
             RM.value(RM.object), V, Type::createNumber());
       }},
      {"index of FastArrayStoreInst",
       [](RawIntegersModule &RM, Value *V) {
         RM.builder.createFastArrayStoreInst(
             RM.builder.getLiteralNumber(1), RM.value(RM.object), V);
       }},
  };
  using RM = RawIntegersModule;
  for (const RawIntegersUser &user : users) {
    EXPECT_TRUE(acceptsOperand(user, &RM::bits32, &RM::bits32)) << user.name;
    EXPECT_FALSE(acceptsOperand(user, &RM::bits32, &RM::bitsOrString))
        << user.name << " with a union";
  }
  // The operations, which come first, take nothing else either.
  for (unsigned i = 0; i < 8; ++i) {
    EXPECT_FALSE(acceptsOperand(users[i], &RM::bits32, &RM::int32))
        << users[i].name << " with a number";
    EXPECT_FALSE(acceptsOperand(users[i], &RM::bits32, &RM::null))
        << users[i].name << " with null";
  }
}

/// All other operands take JavaScript values only.
TEST(IRVerifierTest, RawIntegerOperandsRejected) {
  /// An instruction and the type of the operand that it is created with.
  struct Case {
    RawIntegersUser user;
    RawIntegersType type;
  };
  const RawIntegersType any = &RawIntegersModule::any;
  const RawIntegersType number = &RawIntegersModule::number;
  const RawIntegersType string = &RawIntegersModule::string;
  const RawIntegersType object = &RawIntegersModule::object;
  const Case cases[] = {
      {{"ReturnInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createReturnInst(V);
        }},
       any},
      {{"ThrowInst",
        [](RawIntegersModule &RM, Value *V) { RM.builder.createThrowInst(V); }},
       any},
      {{"CondBranchInst",
        [](RawIntegersModule &RM, Value *V) {
          auto *t = RM.returnBlock();
          RM.builder.createCondBranchInst(V, t, RM.returnBlock());
        }},
       any},
      {{"SwitchInst",
        [](RawIntegersModule &RM, Value *V) {
          auto *def = RM.returnBlock();
          RM.builder.createSwitchInst(
              V, def, {RM.builder.getLiteralNumber(1)}, {RM.returnBlock()});
        }},
       any},
      {{"argument of CallInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallInst(
              RM.value(RM.object),
              RM.builder.getEmptySentinel(),
              false,
              RM.builder.getEmptySentinel(),
              RM.builder.getLiteralUndefined(),
              RM.builder.getLiteralUndefined(),
              {V});
        }},
       any},
      {{"callee of CallInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallInst(
              V,
              RM.builder.getEmptySentinel(),
              false,
              RM.builder.getEmptySentinel(),
              RM.builder.getLiteralUndefined(),
              RM.builder.getLiteralUndefined(),
              {});
        }},
       any},
      {{"this of CallInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallInst(
              RM.value(RM.object),
              RM.builder.getEmptySentinel(),
              false,
              RM.builder.getEmptySentinel(),
              RM.builder.getLiteralUndefined(),
              V,
              {});
        }},
       any},
      {{"CallBuiltinInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallBuiltinInst(BuiltinMethod::Math_abs, {V});
        }},
       any},
      {{"object of LoadPropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createLoadPropertyInst(V, "p");
        }},
       any},
      {{"key of LoadPropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createLoadPropertyInst(RM.value(RM.object), V);
        }},
       any},
      {{"value of StorePropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createStorePropertyInst(V, RM.value(RM.object), "p");
        }},
       any},
      {{"TryStoreGlobalPropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createTryStoreGlobalPropertyInst(
              V, RM.builder.getLiteralString("p"));
        }},
       any},
      {{"DefineOwnPropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createDefineOwnPropertyInst(
              V,
              RM.value(RM.object),
              RM.builder.getLiteralString("p"),
              IRBuilder::PropEnumerable::Yes);
        }},
       any},
      {{"DefineOwnInDenseArrayInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createDefineOwnInDenseArrayInst(
              V, RM.value(RM.object), RM.builder.getLiteralNumber(0));
        }},
       any},
      {{"DeletePropertyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createDeletePropertyInst(RM.value(RM.object), V);
        }},
       any},
      {{"AllocObjectLiteralInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAllocObjectLiteralInst(
              {{RM.builder.getLiteralString("p"), V}});
        }},
       any},
      {{"value of PrStoreInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createPrStoreInst(
              V,
              RM.value(RM.object),
              0,
              RM.builder.getLiteralString("p"),
              false);
        }},
       any},
      {{"object of PrLoadInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createPrLoadInst(
              V, 0, RM.builder.getLiteralString("p"), Type::createNumber());
        }},
       object},
      {{"array of FastArrayLoadInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFastArrayLoadInst(
              V, RM.builder.getLiteralNumber(0), Type::createNumber());
        }},
       object},
      {{"array of FastArrayStoreInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFastArrayStoreInst(
              RM.builder.getLiteralNull(), V, RM.builder.getLiteralNumber(0));
        }},
       object},
      {{"value of FastArrayStoreInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFastArrayStoreInst(
              V, RM.value(RM.object), RM.builder.getLiteralNumber(0));
        }},
       any},
      {{"FastArrayPushInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFastArrayPushInst(V, RM.value(RM.object));
        }},
       any},
      {{"FastArrayLengthInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFastArrayLengthInst(V);
        }},
       object},
      {{"NumberToBitsInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createNumberToBits(V);
        }},
       number},
      {{"AsNumberInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAsNumberInst(V);
        }},
       any},
      {{"AsNumericInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAsNumericInst(V);
        }},
       any},
      {{"AsInt32Inst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAsInt32Inst(V);
        }},
       any},
      {{"AsUint32Inst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAsUint32Inst(V);
        }},
       any},
      {{"AddEmptyStringInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createAddEmptyStringInst(V);
        }},
       any},
      {{"ToPropertyKeyInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createToPropertyKeyInst(V);
        }},
       any},
      {{"CoerceThisNSInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCoerceThisNSInst(V);
        }},
       any},
      {{"GetConstructedObjectInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createGetConstructedObjectInst(
              RM.builder.createAllocObjectLiteralInst(), V);
        }},
       any},
      {{"ImulInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createImulInst(V, RM.builder.getLiteralNumber(3));
        }},
       any},
      {{"UnaryOperatorInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createUnaryOperatorInst(V, ValueKind::UnaryMinusInstKind);
        }},
       any},
      {{"UnaryBangInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createUnaryOperatorInst(V, ValueKind::UnaryBangInstKind);
        }},
       any},
      {{"left operand of BinaryAddInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              V, RM.builder.getLiteralNumber(1), ValueKind::BinaryAddInstKind);
        }},
       any},
      {{"right operand of BinaryLessThanInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              RM.builder.getLiteralNull(),
              V,
              ValueKind::BinaryLessThanInstKind);
        }},
       any},
      {{"BinaryStrictlyEqualInst with a string",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              V,
              RM.builder.getLiteralString("s"),
              ValueKind::BinaryStrictlyEqualInstKind);
        }},
       any},
      {{"BinaryStrictlyNotEqualInst with null or a string",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              RM.value(RM.tc.unionTy(Type::createNull(), Type::createString())),
              V,
              ValueKind::BinaryStrictlyNotEqualInstKind);
        }},
       any},
      {{"BinaryEqualInst with itself",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              V, V, ValueKind::BinaryEqualInstKind);
        }},
       any},
      {{"BinaryNotEqualInst with a boolean",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createBinaryOperatorInst(
              V,
              RM.builder.getLiteralBool(true),
              ValueKind::BinaryNotEqualInstKind);
        }},
       any},
      {{"branch on an equality with a string",
        [](RawIntegersModule &RM, Value *V) {
          auto *trueDest = RM.returnBlock();
          RM.builder.createHBCCompareBranchInst(
              V,
              RM.builder.getLiteralString("s"),
              ValueKind::CmpBrStrictlyEqualInstKind,
              trueDest,
              RM.returnBlock());
        }},
       any},
      {{"branch on a comparison with null",
        [](RawIntegersModule &RM, Value *V) {
          auto *trueDest = RM.returnBlock();
          RM.builder.createHBCCompareBranchInst(
              V,
              RM.builder.getLiteralNull(),
              ValueKind::CmpBrLessThanInstKind,
              trueDest,
              RM.returnBlock());
        }},
       any},
      {{"argument of another builtin than checkedTypeCast",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallBuiltinInst(
              BuiltinMethod::HermesBuiltin_throwTypeError, {V});
        }},
       any},
      {{"second argument of the builtin checkedTypeCast",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createCallBuiltinInst(
              BuiltinMethod::HermesBuiltin_checkedTypeCast,
              {RM.builder.getLiteralNull(), V});
        }},
       any},
      {{"FUnaryMathInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFUnaryMathInst(ValueKind::FNegateKind, V);
        }},
       number},
      {{"FBinaryMathInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFBinaryMathInst(ValueKind::FAddInstKind, V, V);
        }},
       number},
      {{"FCompareInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createFCompareInst(ValueKind::FEqualInstKind, V, V);
        }},
       number},
      {{"StringConcatInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createStringConcatInst(
              {V, RM.builder.getLiteralString("s")});
        }},
       string},
      {{"LoadParentNoTrapsInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createLoadParentNoTrapsInst(V);
        }},
       object},
      {{"ThrowIfThisInitializedInst",
        [](RawIntegersModule &RM, Value *V) {
          RM.builder.createThrowIfThisInitializedInst(V);
        }},
       any},
  };
  using RM = RawIntegersModule;
  for (const Case &c : cases) {
    EXPECT_TRUE(acceptsOperand(c.user, c.type, c.type)) << c.user.name;
    EXPECT_FALSE(acceptsOperand(c.user, c.type, &RM::bits32))
        << c.user.name << " with bits32";
    EXPECT_FALSE(acceptsOperand(c.user, c.type, &RM::bitsOrString))
        << c.user.name << " with a union";
  }
}

/// Only some instructions can return a raw integer.
TEST(IRVerifierTest, RawIntegerResults) {
  /// Add an instruction that returns a JavaScript value.
  using Creator = Instruction *(*)(RawIntegersModule & RM);
  const Creator creators[] = {
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createLoadPropertyInst(RM.value(RM.object), "p");
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createCallInst(
            RM.value(RM.object),
            RM.builder.getEmptySentinel(),
            false,
            RM.builder.getEmptySentinel(),
            RM.builder.getLiteralUndefined(),
            RM.builder.getLiteralUndefined(),
            {});
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createPrLoadInst(
            RM.value(RM.object),
            0,
            RM.builder.getLiteralString("p"),
            Type::createNumber());
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createFastArrayLoadInst(
            RM.value(RM.object),
            RM.builder.getLiteralNumber(0),
            Type::createNumber());
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createBinaryOperatorInst(
            RM.builder.getLiteralNumber(1),
            RM.builder.getLiteralNumber(2),
            ValueKind::BinaryOrInstKind);
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createAsInt32Inst(RM.builder.getLiteralNumber(1));
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createImulInst(
            RM.builder.getLiteralNumber(1), RM.builder.getLiteralNumber(2));
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return llvh::cast<Instruction>(
            RM.builder.createSBitsToNumber(RM.value(Type::createBits32())));
      },
      [](RawIntegersModule &RM) -> Instruction * {
        return RM.builder.createBitsCompareInst(
            ValueKind::BEqInstKind,
            RM.builder.getLiteralBits32(1),
            RM.builder.getLiteralBits32(2));
      },
  };
  for (Creator create : creators) {
    std::string name;
    {
      RawIntegersModule RM;
      name = create(RM)->getName().str();
      EXPECT_TRUE(RM.isValid()) << name;
    }
    for (RawIntegersType t :
         {&RawIntegersModule::bits32, &RawIntegersModule::bitsOrNull}) {
      RawIntegersModule RM;
      create(RM)->setType(RM.*t);
      EXPECT_FALSE(RM.isValid())
          << name << " of type " << typeStr(RM.tc, RM.*t);
    }
  }
}

/// The builtin checkedTypeCast returns its argument, so it does not change a
/// number to a raw integer or the reverse.
TEST(IRVerifierTest, RawIntegersInCastCalls) {
  using RM = RawIntegersModule;
  auto isValidCall = [](RawIntegersType from, RawIntegersType to) {
    RawIntegersModule RM;
    RM.builder
        .createCallBuiltinInst(
            BuiltinMethod::HermesBuiltin_checkedTypeCast,
            {RM.value(RM.*from), RM.builder.getLiteralNumber(1)})
        ->setType(RM.*to);
    return RM.isValid();
  };
  EXPECT_TRUE(isValidCall(&RM::bitsOrString, &RM::bits32));
  EXPECT_TRUE(isValidCall(&RM::bitsOrString, &RM::string));
  EXPECT_TRUE(isValidCall(&RM::string, &RM::bits32));
  EXPECT_TRUE(isValidCall(&RM::any, &RM::number));
  EXPECT_FALSE(isValidCall(&RM::number, &RM::bits32));
  EXPECT_FALSE(isValidCall(&RM::any, &RM::bitsOrString));
  EXPECT_FALSE(isValidCall(&RM::bitsOrString, &RM::number));

  RawIntegersModule module;
  module.builder.createCallBuiltinInst(
      BuiltinMethod::HermesBuiltin_checkedTypeCast, {});
  EXPECT_FALSE(module.isValid());
}

/// Untyped code can call every function, so its parameters and its result are
/// JavaScript values.
TEST(IRVerifierTest, RawIntegerParametersAndResults) {
  for (RawIntegersType t :
       {&RawIntegersModule::bits32,
        &RawIntegersModule::bitsOrNull,
        &RawIntegersModule::uint32OrString}) {
    bool isValid = t == &RawIntegersModule::uint32OrString;
    {
      RawIntegersModule RM;
      RM.builder.createJSDynamicParam(RM.F, "p")->setType(RM.*t);
      EXPECT_EQ(RM.isValid(), isValid);
    }
    {
      RawIntegersModule RM;
      RM.F->setReturnType(RM.*t);
      EXPECT_EQ(RM.isValid(), isValid);
    }
  }
}

/// A module that contains a raw integer must say so.
TEST(IRVerifierTest, RawIntegersInModuleWithout) {
  const Type bits32 = Type::createBits32();
  {
    // The result of an instruction.
    RawIntegersModule RM;
    RM.value(bits32);
    EXPECT_TRUE(RM.isValid());
    RM.M.setHasRawIntegers(false);
    EXPECT_FALSE(RM.isValid());
  }
  {
    // An operand.
    RawIntegersModule RM;
    RM.builder.createTypeOfInst(RM.builder.getLiteralBits32(1));
    EXPECT_TRUE(RM.isValid());
    RM.M.setHasRawIntegers(false);
    EXPECT_FALSE(RM.isValid());
  }
  {
    // A variable that nothing uses.
    RawIntegersModule RM;
    RM.builder.createVariable(RM.scope->getVariableScope(), "v", bits32, false);
    EXPECT_TRUE(RM.isValid());
    RM.M.setHasRawIntegers(false);
    EXPECT_FALSE(RM.isValid());
  }
}

/// What a phi or move passes on must fit its type if one of the two contains
/// raw integers.
TEST(IRVerifierTest, RawIntegersPassedOn) {
  /// Add an instruction that passes \p V on.
  using Creator = Instruction *(*)(RawIntegersModule & RM, Value * V);
  const Creator creators[] = {
      [](RawIntegersModule &RM, Value *V) -> Instruction * {
        BasicBlock *entry = RM.builder.getInsertionBlock();
        RM.nextBlock();
        return RM.builder.createPhiInst({V}, {entry});
      },
      [](RawIntegersModule &RM, Value *V) -> Instruction * {
        return RM.builder.createMovInst(V);
      },
      [](RawIntegersModule &RM, Value *V) -> Instruction * {
        return RM.builder.createImplicitMovInst(V);
      },
      [](RawIntegersModule &RM, Value *V) -> Instruction * {
        return RM.builder.createLIRSpillMovInst(llvh::cast<Instruction>(V));
      },
  };
  struct Case {
    RawIntegersType operand;
    RawIntegersType result;
    bool valid;
  };
  using RM = RawIntegersModule;
  const Case cases[] = {
      {&RM::bits32, &RM::bits32, true},
      {&RM::bits32, &RM::bitsOrString, true},
      {&RM::string, &RM::bitsOrString, true},
      {&RM::number, &RM::bits32, false},
      {&RM::number, &RM::bitsOrString, false},
      {&RM::bits32, &RM::number, false},
      {&RM::bitsOrString, &RM::bits32, false},
      {&RM::bitsOrString, &RM::string, false},
      {&RM::bitsOrString, &RM::bitsOrNull, false},
      {&RM::string, &RM::bits32, false},
      // Without raw integers, the types can differ.
      {&RM::string, &RM::number, true},
  };
  for (Creator create : creators) {
    for (const Case &c : cases) {
      RawIntegersModule module;
      Instruction *inst = create(module, module.value(module.*c.operand));
      inst->setType(module.*c.result);
      EXPECT_EQ(module.isValid(), c.valid)
          << inst->getName().str() << " of "
          << typeStr(module.tc, module.*c.operand) << " with type "
          << typeStr(module.tc, module.*c.result);
    }
  }
  RawIntegersModule module;
  module.builder.createLIRLoadConstInst(module.builder.getLiteralNumber(1))
      ->setType(module.bits32);
  EXPECT_FALSE(module.isValid());
}

/// The phis of a loop that mix raw integers and numbers. addEntry() and
/// createPhiInst() cannot make them, because there is no such union.
TEST(IRVerifierTest, RawIntegersAndNumbersInPhi) {
  for (bool mixed : {false, true}) {
    RawIntegersModule RM;
    BasicBlock *entry = RM.builder.getInsertionBlock();
    BasicBlock *loop = RM.nextBlock();
    Value *one = RM.builder.getLiteralBits32(1);
    auto *phi = RM.builder.createPhiInst({one, one}, {entry, loop});
    if (mixed)
      phi->setOperand(RM.builder.getLiteralNumber(1), 2);
    RM.builder.createCondBranchInst(
        RM.value(Type::createBoolean()), loop, RM.returnBlock());
    EXPECT_EQ(RM.isValid(), !mixed);
  }
}

/// A cast, narrow or TDZ check never makes a raw integer of a number or the
/// reverse. Its operand can be something else, if it always fails.
TEST(IRVerifierTest, RawIntegersInCasts) {
  struct Case {
    RawIntegersType operand;
    RawIntegersType result;
    bool valid;
  };
  using RM = RawIntegersModule;
  const Case cases[] = {
      {&RM::bitsOrString, &RM::bits32, true},
      {&RM::bitsOrString, &RM::string, true},
      {&RM::bitsOrString, &RM::bitsOrString, true},
      {&RM::bits32, &RM::bitsOrString, true},
      {&RM::null, &RM::bits32, true},
      {&RM::bits32, &RM::null, true},
      {&RM::string, &RM::bitsOrString, true},
      {&RM::bitsOrString, &RM::number, false},
      {&RM::bitsOrString, &RM::numberOrString, false},
      {&RM::bits32, &RM::any, false},
      {&RM::bits32, &RM::number, false},
      {&RM::numberOrString, &RM::bits32, false},
      {&RM::numberOrString, &RM::bitsOrString, false},
      {&RM::number, &RM::bits32, false},
      {&RM::any, &RM::bits32, false},
      {&RM::any, &RM::string, true},
  };
  for (const Case &c : cases) {
    for (ValueKind kind :
         {ValueKind::CheckedTypeCastInstKind,
          ValueKind::UnionNarrowTrustedInstKind,
          ValueKind::ThrowIfInstKind}) {
      RawIntegersModule module;
      IRBuilder &builder = module.builder;
      Value *V = module.value(module.*c.operand);
      Type result = module.*c.result;
      Instruction *inst;
      if (kind == ValueKind::CheckedTypeCastInstKind) {
        inst = builder.createCheckedTypeCastInst(V, result);
      } else if (kind == ValueKind::UnionNarrowTrustedInstKind) {
        inst = builder.createUnionNarrowTrustedInst(V, result);
      } else {
        inst = builder.createThrowIfInst(V, Type::createEmpty());
        inst->setType(result);
      }
      EXPECT_EQ(module.isValid(), c.valid)
          << inst->getName().str() << " of "
          << typeStr(module.tc, module.*c.operand) << " with type "
          << typeStr(module.tc, result);
    }
  }
}

/// The target of a cast decides which values pass, also if the type of the cast
/// says that some of them do not come in.
TEST(IRVerifierTest, RawIntegersInTargetOfCast) {
  struct Case {
    RawIntegersType operand;
    RawIntegersType target;
    RawIntegersType result;
    bool valid;
  };
  using RM = RawIntegersModule;
  const Case cases[] = {
      {&RM::bitsOrString, &RM::bitsOrString, &RM::string, true},
      {&RM::bitsOrString, &RM::numberOrString, &RM::string, false},
      {&RM::numberOrString, &RM::numberOrString, &RM::string, true},
      {&RM::numberOrString, &RM::bitsOrString, &RM::string, false},
      {&RM::numberOrString, &RM::string, &RM::bits32, false},
      {&RM::bitsOrString, &RM::string, &RM::number, false},
  };
  for (const Case &c : cases) {
    RawIntegersModule module;
    module.builder
        .createCheckedTypeCastInst(
            module.value(module.*c.operand), module.*c.target)
        ->setType(module.*c.result);
    EXPECT_EQ(module.isValid(), c.valid) << "case " << (&c - cases);
  }
}

/// The types of the conversions between numbers and raw integers.
TEST(IRVerifierTest, RawIntegerConversions) {
  struct Case {
    ValueKind kind;
    RawIntegersType operand;
    RawIntegersType result;
    bool valid;
  };
  using RM = RawIntegersModule;
  const ValueKind toBits = ValueKind::NumberToBitsInstKind;
  const ValueKind fromSigned = ValueKind::SBitsToNumberInstKind;
  const ValueKind fromUnsigned = ValueKind::UBitsToNumberInstKind;
  const Case cases[] = {
      {toBits, &RM::number, &RM::bits32, true},
      {toBits, &RM::uint32, &RM::bits32, true},
      {toBits, &RM::numberOrString, &RM::bitsOrString, true},
      // The type of the operand has become smaller.
      {toBits, &RM::number, &RM::bitsOrString, true},
      {toBits, &RM::string, &RM::bitsOrString, true},
      {toBits, &RM::string, &RM::string, true},
      // The result has no place for one of the values.
      {toBits, &RM::numberOrString, &RM::bits32, false},
      {toBits, &RM::numberOrString, &RM::string, false},
      {toBits, &RM::string, &RM::bits32, false},
      {toBits, &RM::number, &RM::string, false},
      {toBits, &RM::bits32, &RM::bits32, false},
      {toBits, &RM::bitsOrString, &RM::bitsOrString, false},
      {toBits, &RM::number, &RM::number, false},
      {toBits, &RM::numberOrString, &RM::uint32OrString, false},
      {fromSigned, &RM::bits32, &RM::int32, true},
      {fromSigned, &RM::bits32, &RM::uint31, true},
      {fromSigned, &RM::null, &RM::int32, true},
      {fromSigned, &RM::bits32, &RM::uint32, false},
      {fromSigned, &RM::bits32, &RM::number, false},
      {fromSigned, &RM::bits32, &RM::bits32, false},
      {fromSigned, &RM::number, &RM::int32, false},
      {fromSigned, &RM::bitsOrString, &RM::uint32OrString, false},
      {fromUnsigned, &RM::bits32, &RM::uint32, true},
      {fromUnsigned, &RM::bits32, &RM::uint31, true},
      {fromUnsigned, &RM::bitsOrString, &RM::uint32OrString, true},
      {fromUnsigned, &RM::bits32, &RM::uint32OrString, true},
      {fromUnsigned, &RM::null, &RM::uint32, true},
      {fromUnsigned, &RM::bits32, &RM::int32, false},
      {fromUnsigned, &RM::bits32, &RM::number, false},
      {fromUnsigned, &RM::bitsOrString, &RM::bitsOrString, false},
      {fromUnsigned, &RM::uint32OrString, &RM::uint32OrString, false},
  };
  for (const Case &c : cases) {
    RawIntegersModule module;
    IRBuilder &builder = module.builder;
    Value *operand = module.value(module.*c.operand);
    Value *created;
    if (c.kind == toBits) {
      created = builder.createNumberToBits(module.value(module.number));
    } else if (c.kind == fromSigned) {
      created = builder.createSBitsToNumber(module.value(module.bits32));
    } else {
      created = builder.createUBitsToNumber(module.value(module.bits32));
    }
    auto *conversion = llvh::cast<Instruction>(created);
    ASSERT_EQ(conversion->getKind(), c.kind);
    conversion->setOperand(operand, 0);
    conversion->setType(module.*c.result);
    EXPECT_EQ(module.isValid(), c.valid)
        << conversion->getName().str() << " of "
        << typeStr(module.tc, module.*c.operand) << " with type "
        << typeStr(module.tc, module.*c.result);
  }
}

/// The types of the operations on raw integers, and the divisor of UModInst,
/// which has to stay a literal in every stage.
TEST(IRVerifierTest, RawIntegerOperations) {
  const Type bits32 = Type::createBits32();
  /// The operand that replaces the divisor 7.
  enum Divisor { Same, Zero, Variable };
  for (Divisor divisor : {Same, Zero, Variable}) {
    RawIntegersModule RM;
    Value *variable = RM.value(bits32);
    auto *mod = RM.builder.createBitsBinaryInst(
        ValueKind::UModInstKind, variable, RM.builder.getLiteralBits32(7));
    if (divisor != Same) {
      mod->setOperand(
          divisor == Zero ? RM.builder.getLiteralBits32(0) : variable,
          BitsBinaryInst::RightIdx);
    }
    EXPECT_EQ(RM.isValid(), divisor == Same) << divisor;
  }
  {
    // Other operations can have 0 as their second operand.
    RawIntegersModule RM;
    RM.builder.createBitsBinaryInst(
        ValueKind::BAddInstKind,
        RM.value(bits32),
        RM.builder.getLiteralBits32(0));
    EXPECT_TRUE(RM.isValid());
  }
  {
    RawIntegersModule RM;
    RM.builder
        .createBitsBinaryInst(
            ValueKind::BAddInstKind, RM.value(bits32), RM.value(bits32))
        ->setType(Type::createInt32());
    EXPECT_FALSE(RM.isValid());
  }
  {
    RawIntegersModule RM;
    RM.builder
        .createBitsCompareInst(
            ValueKind::BEqInstKind, RM.value(bits32), RM.value(bits32))
        ->setType(Type::createInt32());
    EXPECT_FALSE(RM.isValid());
  }
  for (bool isUnion : {true, false}) {
    RawIntegersModule RM;
    Type either = RM.tc.unionTy(bits32, Type::createString());
    RM.builder.createLIRBitsToUnionInst(RM.value(bits32), either)
        ->setType(isUnion ? either : bits32);
    EXPECT_EQ(RM.isValid(), isUnion);
  }
}

#endif // HERMES_SLOW_DEBUG

} // end anonymous namespace
