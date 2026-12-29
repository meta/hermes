/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/AST/Context.h"
#include "hermes/IR/CFG.h"
#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Utils/Dumper.h"

#include "gtest/gtest.h"

#include "llvh/Support/raw_ostream.h"

#include <limits>
#include <string>

using namespace hermes;

namespace {

/// Add a tiny test to make sure that we can construct a tiny program using the
/// IRBuilder.
TEST(BuilderTest, SimpleSmokeTest) {
  std::string Result;
  llvh::raw_string_ostream OS(Result);

  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  Builder.createTopLevelFunction("global", true);
  auto F = Builder.createFunction(
      "main", Function::DefinitionKind::ES5Function, true);
  auto BB = Builder.createBasicBlock(F);
  Builder.createJSDynamicParam(F, "argc");
  Builder.createJSDynamicParam(F, "argv");
  Builder.setInsertionBlock(BB);
  auto *branch = Builder.createBranchInst(BB);

  EXPECT_EQ(F, branch->getFunction());
  EXPECT_EQ(&M, branch->getModule());

  EXPECT_TRUE(F);
  EXPECT_TRUE(BB);

  irdumper::IRPrinter D(M, OS);
  D.visit(M);

  std::string Res = OS.str();
  std::size_t found = Res.find("main");
  EXPECT_TRUE(found != std::string::npos);
}

TEST(BuilderTest, BuildCFG) {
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
}

TEST(BuilderTest, ReplaceAllUsesWith) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testRAUW", Function::DefinitionKind::ES5Function, true);
  auto Cond = Builder.createJSDynamicParam(F, "cond");
  auto Arg2 = Builder.createJSDynamicParam(F, "two");
  auto Arg3 = Builder.createJSDynamicParam(F, "three");

  auto Entry = Builder.createBasicBlock(F);
  auto Left = Builder.createBasicBlock(F);
  auto Right = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(Entry);
  auto A0 =
      Builder.createAllocStackInst("some_variable", Type::createAnyType());
  auto A1 =
      Builder.createAllocStackInst("another_variable", Type::createAnyType());
  Builder.createCondBranchInst(Cond, Left, Right);

  Builder.setInsertionBlock(Left);
  auto RetL = Builder.createReturnInst(Arg2);

  Builder.setInsertionBlock(Right);
  auto RetR = Builder.createReturnInst(Arg3);

  // The left BB now returns A0.
  Arg2->replaceAllUsesWith(A0);

  // The right BB now returns A0.
  Arg3->replaceAllUsesWith(A0);

  // This is ok, Arg1 has no users.
  Arg3->replaceAllUsesWith(A0);

  // The left return value returns nothing.
  RetL->setOperand(nullptr, 0);

  // The left return now returns A1.
  RetL->setOperand(A1, 0);

  // Return values have no users.
  EXPECT_EQ((int)RetL->getNumUsers(), 0);
  EXPECT_EQ((int)RetR->getNumUsers(), 0);

  // The allocas have one user each (the return instructions).
  EXPECT_EQ((int)A0->getNumUsers(), 1);
  EXPECT_EQ((int)A1->getNumUsers(), 1);

  // The condition variable has a single user (the branch).
  EXPECT_EQ((int)Cond->getNumUsers(), 1);

  // Arg2 and Arg3 have no users now.
  EXPECT_EQ((int)Arg2->getNumUsers(), 0);
  EXPECT_EQ((int)Arg3->getNumUsers(), 0);

  // Validate successors and predecessors.
  EXPECT_TRUE(pred_empty(Entry));
  EXPECT_EQ((int)succ_count(Entry), 2);

  EXPECT_TRUE(succ_empty(Left));
  EXPECT_TRUE(succ_empty(Right));

  EXPECT_EQ((int)pred_count(Left), 1);
  EXPECT_EQ((int)pred_count(Right), 1);
}

TEST(BuilderTest, Identifiers) {
  Context Ctx;

  Identifier First = Ctx.getIdentifier("first");
  Identifier Second = Ctx.getIdentifier("second");
  Identifier FirstAgain = Ctx.getIdentifier("first");

  // Make sure that the size of the identifier remains small.
  static_assert(sizeof(Identifier) <= sizeof(size_t), "Identifier is too big!");

  EXPECT_NE(First, Second);
  EXPECT_EQ(First, FirstAgain);

  EXPECT_EQ(Ctx.toString(First), "first");
  EXPECT_EQ(Ctx.toString(Second), "second");
}

TEST(BuilderTest, TestValueTypes) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "a_function_with_tests", Function::DefinitionKind::ES5Function, true);

  auto Cond = Builder.createJSDynamicParam(F, "cond");
  Cond->setType(Type::createBoolean());

  auto X = Builder.createJSDynamicParam(F, "x");
  X->setType(Type::createNumber());

  Builder.setInsertionBlock(Builder.createBasicBlock(F));
  Builder.createReturnInst(X);

  EXPECT_EQ(Type::createBoolean(), Cond->getType());
  EXPECT_EQ(Type::createNumber(), X->getType());

  EXPECT_NE(Type::createNumber(), Type::createBoolean());
  EXPECT_EQ(Type::createNumber(), Type::createNumber());

  EXPECT_TRUE(Cond->getType().isBooleanType());
  EXPECT_FALSE(Cond->getType().isNumberType());
  EXPECT_FALSE(X->getType().isBooleanType());

  EXPECT_TRUE(X->getType().isNumberType());

  X->setType(Type::createBoolean());
  EXPECT_FALSE(X->getType().isNumberType());
  EXPECT_TRUE(X->getType().isBooleanType());
  EXPECT_TRUE(M.getTypeContext().isPrimitive(X->getType()));
  EXPECT_FALSE(X->getType().isNullType());

  X->setType(Type::createBoolean());
  EXPECT_TRUE(X->getType().isBooleanType());
  EXPECT_FALSE(X->getType().isNoType());
}

TEST(BuilderTest, Types) {
  TypeContext tc;
  Type T = Type::createAnyEmptyUninit();
  EXPECT_FALSE(T.isNoType());
  EXPECT_TRUE(T.isAnyEmptyUninitType());

  Type W = tc.unionTy(Type::createNumber(), Type::createBoolean());
  EXPECT_FALSE(W.isAnyEmptyUninitType());
  EXPECT_TRUE(tc.isPrimitive(W));
  EXPECT_FALSE(W.isStringType());
  EXPECT_FALSE(W.isObjectType());

  EXPECT_EQ(
      Type::createAnyEmptyUninit(),
      tc.unionTy(Type::createAnyEmptyUninit(), Type::createBoolean()));

  // Interning: two calls with the same operands return the same Type value.
  EXPECT_EQ(
      tc.unionTy(Type::createNumber(), Type::createString()),
      tc.unionTy(Type::createNumber(), Type::createString()));

  Type U = tc.unionTy(Type::createUndefined(), Type::createObject());
  EXPECT_FALSE(U.isObjectType());
  EXPECT_FALSE(U.isBooleanType());

  Type R = tc.unionTy(Type::createNumber(), Type::createObject());
  EXPECT_FALSE(R.isAnyEmptyUninitType());
  EXPECT_FALSE(tc.isPrimitive(R));
  EXPECT_FALSE(R.isNumberType());
  EXPECT_FALSE(R.isObjectType());
}

// A function's closure type is the signature carried in its FunctionCode type,
// or, for untyped code, untypedFunction with the async or generator flag of the
// function's IR class.
TEST(BuilderTest, ClosureTypeFromFunctionCode) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  TypeContext &tc = M.getTypeContext();
  IRBuilder Builder(&M);
  Function *outer = Builder.createFunction(
      "outer", Function::DefinitionKind::ES5Function, true);
  Function *F =
      Builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  Type sig = tc.createFunction(
      Type::createNumber(),
      Type::createNoType(),
      Type::createNoType(),
      {FunctionParam{Type::createString().getRawId(), true}},
      false,
      false);

  EXPECT_EQ(tc.createUntypedFunctionCode(), F->getType());
  EXPECT_EQ(tc.createUntypedFunction(false, false), F->getFunctionType());

  F->setType(tc.createFunctionCode(sig));
  Builder.setInsertionBlock(Builder.createBasicBlock(outer));
  BaseScopeInst *scope = Builder.createCreateScopeInst(
      Builder.createVariableScope(nullptr), Builder.getEmptySentinel());
  CreateFunctionInst *closure = Builder.createCreateFunctionInst(scope, F);

  EXPECT_EQ(sig, F->getFunctionType());
  EXPECT_EQ(sig, closure->getType());

  // The flags of an untyped closure come from the code's IR function class.
  Function *A = Builder.createAsyncFunction(
      Ctx->getIdentifier("a"),
      Function::DefinitionKind::ES5Function,
      true,
      CustomDirectives{});
  Function *G = Builder.createGeneratorFunction(
      Ctx->getIdentifier("g"),
      Function::DefinitionKind::ES5Function,
      true,
      CustomDirectives{});
  EXPECT_EQ(tc.createUntypedFunction(true, false), A->getFunctionType());
  EXPECT_EQ(tc.createUntypedFunction(false, true), G->getFunctionType());
}

// A function marked as the constructor of a class has the class constructor
// type as its closure type, whatever its code type; an unmarked one has its
// signature (DS8).
TEST(BuilderTest, MarkedFunctionClosureIsClassConstructor) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  TypeContext &tc = M.getTypeContext();
  IRBuilder Builder(&M);
  Function *outer = Builder.createFunction(
      "outer", Function::DefinitionKind::ES5Function, true);
  Function *F = Builder.createFunction(
      "F", Function::DefinitionKind::ES6BaseConstructor, true);
  Type cls =
      tc.createClassInstance(Type::createNoType(), Ctx->getIdentifier("C"), {});
  Type sig = tc.createFunction(
      Type::createUndefined(),
      cls,
      Type::createNoType(),
      {FunctionParam{Type::createNumber().getRawId(), false}},
      false,
      false);
  Type ctorC = tc.createClassConstructor(cls);
  F->setType(tc.createFunctionCode(sig));

  EXPECT_TRUE(F->getClassConstructorType().isNoType());
  EXPECT_EQ(sig, F->findFunctionType());

  F->setClassConstructorType(ctorC);
  Builder.setInsertionBlock(Builder.createBasicBlock(outer));
  BaseScopeInst *scope = Builder.createCreateScopeInst(
      Builder.createVariableScope(nullptr), Builder.getEmptySentinel());
  CreateFunctionInst *closure = Builder.createCreateFunctionInst(scope, F);

  EXPECT_EQ(ctorC, F->getClassConstructorType());
  EXPECT_EQ(ctorC, F->findFunctionType());
  EXPECT_EQ(ctorC, F->getFunctionType());
  EXPECT_EQ(ctorC, closure->getType());
  EXPECT_EQ(tc.createFunctionCode(sig), F->getType());

  // Untyped code, as a legacy implicit constructor has: the mark is found
  // without creating the untypedFunction entry.
  NormalFunction *K = Builder.createFunction(
      "K", Function::DefinitionKind::ES6BaseConstructor, true);
  K->setClassConstructorType(ctorC);
  EXPECT_EQ(ctorC, K->findFunctionType());
  EXPECT_FALSE(tc.findUntypedFunction(false, false).hasValue());
  auto *homeObject =
      Builder.createAllocStackInst("homeObject", Type::createObject());
  CreateClassInst *classClosure = Builder.createCreateClassInst(
      scope, K, Builder.getEmptySentinel(), homeObject);
  EXPECT_EQ(ctorC, classClosure->getType());
}

// The death test relies on an assertion firing.
#ifndef NDEBUG
// A function is marked as the constructor of one class only: marking it again
// with the same type is allowed, with another asserts.
TEST(BuilderDeathTest, ClassConstructorMarkSetOnce) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  TypeContext &tc = M.getTypeContext();
  IRBuilder Builder(&M);
  Function *F = Builder.createFunction(
      "F", Function::DefinitionKind::ES6BaseConstructor, true);
  Type ctorC = tc.createClassConstructor(tc.createClassInstance(
      Type::createNoType(), Ctx->getIdentifier("C"), {}));
  Type ctorD = tc.createClassConstructor(tc.createClassInstance(
      Type::createNoType(), Ctx->getIdentifier("D"), {}));

  F->setClassConstructorType(ctorC);
  F->setClassConstructorType(ctorC);
  EXPECT_EQ(ctorC, F->getClassConstructorType());
  EXPECT_DEATH_IF_SUPPORTED(
      F->setClassConstructorType(ctorD),
      "Assertion.*a function is the constructor of one class");
}
#endif // !NDEBUG

TEST(BuilderTest, CreateAndManipulateFrameTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "a_function_with_a_scope", Function::DefinitionKind::ES5Function, true);

  Builder.createJSDynamicParam(F, "cond");

  auto X = Builder.createJSDynamicParam(F, "x");
  Builder.setInsertionBlock(Builder.createBasicBlock(F));

  Identifier SomeName0 = Ctx->getIdentifier("some_name");
  Identifier SomeName1 = Ctx->getIdentifier("another_name");

  auto A0 = Builder.createAllocStackInst(SomeName0, Type::createAnyType());
  auto A1 = Builder.createAllocStackInst(SomeName1, Type::createAnyType());

  auto Val0 = Builder.createLoadStackInst(A0);
  auto Val1 = Builder.createLoadStackInst(A1);

  Builder.createStoreStackInst(X, A1);
  Builder.createStoreStackInst(Val1, A0);

  Builder.createReturnInst(Val0);
}

TEST(BuilderTest, NestedFunctionFrameTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto Caller = Builder.createFunction(
      "caller", Function::DefinitionKind::ES5Function, true);
  auto Callee = Builder.createFunction(
      "callee", Function::DefinitionKind::ES5Function, true);

  Builder.setInsertionBlock(Builder.createBasicBlock(Caller));
  auto A0 = Builder.createAllocStackInst("one", Type::createAnyType());
  auto A1 = Builder.createAllocStackInst("two", Type::createAnyType());
  Builder.createReturnInst(Builder.createLoadStackInst(A0));

  Builder.setInsertionBlock(Builder.createBasicBlock(Callee));
  auto Val0 = Builder.createLoadStackInst(A0);
  auto Val1 = Builder.createLoadStackInst(A1);

  // Swap
  Builder.createStoreStackInst(Val0, A1);
  Builder.createStoreStackInst(Val1, A0);

  // Return something.
  Builder.createReturnInst(Builder.createLoadStackInst(A0));
}

TEST(BuilderTest, LiteralsTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  auto F = Builder.createFunction(
      "testRAUW", Function::DefinitionKind::ES5Function, true);
  Builder.createJSDynamicParam(F, "cond");
  Builder.createJSDynamicParam(F, "two");
  Builder.createJSDynamicParam(F, "three");

  auto Entry = Builder.createBasicBlock(F);
  auto Left = Builder.createBasicBlock(F);
  auto Right = Builder.createBasicBlock(F);

  auto RL = Builder.createBasicBlock(F);
  auto RR = Builder.createBasicBlock(F);

  Builder.setInsertionBlock(Entry);

  auto BoolCond = Builder.getLiteralBool(true);
  Builder.createCondBranchInst(BoolCond, Left, Right);

  Builder.setInsertionBlock(Left);
  Builder.createReturnInst(Builder.getLiteralString("Left Side"));

  Builder.setInsertionBlock(Right);
  Builder.createCondBranchInst(Builder.getLiteralBool(true), RR, RL);

  Builder.setInsertionBlock(RL);
  Builder.createReturnInst(Builder.getLiteralNumber(3.1415926));
  Builder.setInsertionBlock(RR);
  Builder.createReturnInst(Builder.getLiteralNull());
}

TEST(BuilderTest, LiteralConstructionTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);

  auto First = Builder.getLiteralString("first");
  auto Second = Builder.getLiteralString("second");
  EXPECT_NE(First, Second);

  // Make sure that new string literals return the same value.
  for (int i = 0; i < 100; i++) {
    EXPECT_EQ(First, Builder.getLiteralString("first"));
  }

  // Make sure that our literals return the stored value.
  double initialValue = 10.1213;
  LiteralNumber *Num = Builder.getLiteralNumber(initialValue);
  EXPECT_NEAR(Num->getValue(), initialValue, 0.01);

  double sum = 0;
  // Make sure that we are able to load and store a wide range of values.
  for (int i = 1; i < 1000; i++) {
    sum += i + (1 / i);
    EXPECT_NEAR(
        Builder.getLiteralNumber(sum)->getValue(),
        static_cast<double>(sum),
        0.01);
  }

  // Make sure that casting works.
  EXPECT_TRUE(llvh::dyn_cast<LiteralNull>(Builder.getLiteralNull()));
  EXPECT_TRUE(llvh::dyn_cast<LiteralUndefined>(Builder.getLiteralUndefined()));
  EXPECT_TRUE(llvh::dyn_cast<LiteralBool>(Builder.getLiteralBool(true)));
  EXPECT_TRUE(llvh::dyn_cast<LiteralBool>(Builder.getLiteralBool(false)));
  EXPECT_TRUE(
      llvh::dyn_cast<LiteralString>(Builder.getLiteralString("hello world")));
  EXPECT_TRUE(llvh::dyn_cast<LiteralNumber>(Builder.getLiteralNumber(10.23)));
}

/// A bits32 literal is the same for the same bits, and prints as a signed
/// integer.
TEST(BuilderTest, LiteralBits32Test) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);

  LiteralBits32 *minusOne = Builder.getLiteralBits32(0xffffffff);
  EXPECT_EQ(minusOne, Builder.getLiteralBits32(static_cast<uint32_t>(-1)));
  EXPECT_NE(minusOne, Builder.getLiteralBits32(1));
  EXPECT_EQ(minusOne->getData(), 0xffffffffu);
  EXPECT_EQ(minusOne->getType(), Type::createBits32());
  EXPECT_TRUE(llvh::isa<Literal>(minusOne));
  EXPECT_FALSE(llvh::isa<LiteralNumber>(minusOne));

  Function *F =
      Builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  Builder.setInsertionBlock(Builder.createBasicBlock(F));
  auto *add = Builder.createBitsBinaryInst(
      ValueKind::BAddInstKind, minusOne, Builder.getLiteralBits32(0x7fffffff));
  Builder.createReturnInst(Builder.createUBitsToNumber(add));
  std::string text;
  llvh::raw_string_ostream os(text);
  F->dump(os);
  os.flush();
  EXPECT_NE(
      text.find("BAddInst (:bits32) -1: bits32, 2147483647: bits32"),
      std::string::npos)
      << text;
  EXPECT_NE(
      text.find("UBitsToNumberInst (:uint32) %0: bits32"), std::string::npos)
      << text;
}

/// IRBuilder creates a conversion between numbers and raw integers only if one
/// is needed.
TEST(BuilderTest, ConvertRawIntegers) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);
  TypeContext &tc = M.getTypeContext();
  const Type bits32 = Type::createBits32();
  const Type int32 = Type::createInt32();
  const Type uint32 = Type::createUint32();
  const Type uint31 = Type::createUInt31();
  const Type string = Type::createString();
  const Type either = tc.unionTy(int32, uint32);

  Function *F =
      Builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  Builder.setInsertionBlock(Builder.createBasicBlock(F));
  /// \return a value of type \p t.
  auto value = [&](Type t) {
    return Builder.createUnionNarrowTrustedInst(
        Builder.getLiteralUndefined(), t);
  };

  // Literals.
  auto toBits = [&](double d) {
    Value *bits = Builder.createNumberToBits(Builder.getLiteralNumber(d));
    return llvh::cast<LiteralBits32>(bits)->getData();
  };
  EXPECT_EQ(toBits(5), 5u);
  EXPECT_EQ(toBits(-1), 0xffffffffu);
  EXPECT_EQ(toBits(4294967295.0), 0xffffffffu);
  EXPECT_EQ(toBits(4294967297.0), 1u);
  EXPECT_EQ(toBits(-2147483648.0), 0x80000000u);
  EXPECT_EQ(toBits(-0.0), 0u);
  EXPECT_EQ(toBits(-1.5), 0xffffffffu);
  EXPECT_EQ(toBits(std::numeric_limits<double>::quiet_NaN()), 0u);
  EXPECT_EQ(toBits(std::numeric_limits<double>::infinity()), 0u);
  EXPECT_EQ(
      Builder.createSBitsToNumber(Builder.getLiteralBits32(0xffffffff)),
      Builder.getLiteralNumber(-1));
  EXPECT_EQ(
      Builder.createUBitsToNumber(Builder.getLiteralBits32(0xffffffff)),
      Builder.getLiteralNumber(4294967295.0));

  // The types of new conversions.
  EXPECT_EQ(Builder.createNumberToBits(value(int32))->getType(), bits32);
  EXPECT_EQ(
      Builder.createNumberToBits(value(tc.unionTy(int32, string)))->getType(),
      tc.unionTy(bits32, string));
  EXPECT_EQ(Builder.createSBitsToNumber(value(bits32))->getType(), int32);
  EXPECT_EQ(Builder.createUBitsToNumber(value(bits32))->getType(), uint32);
  EXPECT_EQ(
      Builder.createSBitsToNumber(value(tc.unionTy(bits32, string)))->getType(),
      tc.unionTy(int32, string));
  EXPECT_EQ(
      Builder.createUBitsToNumber(value(tc.unionTy(bits32, string)))->getType(),
      tc.unionTy(uint32, string));

  // Conversions with nothing to convert.
  Value *str = value(string);
  EXPECT_EQ(Builder.createNumberToBits(str), str);
  EXPECT_EQ(Builder.createSBitsToNumber(str), str);
  EXPECT_EQ(Builder.createUBitsToNumber(str), str);
  Value *raw = value(tc.unionTy(bits32, string));
  EXPECT_EQ(Builder.createNumberToBits(raw), raw);
  Value *number = value(tc.unionTy(Type::createNumber(), string));
  EXPECT_EQ(Builder.createSBitsToNumber(number), number);
  EXPECT_EQ(Builder.createUBitsToNumber(number), number);

  // Bits that become a number and bits again are the same, whatever the sign.
  for (Type t : {bits32, tc.unionTy(bits32, string)}) {
    Value *bits = value(t);
    EXPECT_EQ(
        Builder.createNumberToBits(Builder.createSBitsToNumber(bits)), bits);
    EXPECT_EQ(
        Builder.createNumberToBits(Builder.createUBitsToNumber(bits)), bits);
  }

  // A number that becomes bits and a number again is the same only if its type
  // says so.
  struct Case {
    Type type;
    bool sameSigned;
    bool sameUnsigned;
  };
  const Case cases[] = {
      {uint31, true, true},
      {int32, true, false},
      {uint32, false, true},
      {either, false, false},
      {Type::createNumber(), false, false}};
  for (const Case &c : cases) {
    for (Type t : {c.type, tc.unionTy(c.type, string)}) {
      Value *n = value(t);
      Value *bits = Builder.createNumberToBits(n);
      EXPECT_EQ(Builder.createSBitsToNumber(bits) == n, c.sameSigned);
      EXPECT_EQ(Builder.createUBitsToNumber(bits) == n, c.sameUnsigned);
    }
  }
}

TEST(BuilderTest, PropertyTest) {
  auto Ctx = std::make_shared<Context>();
  Module M{Ctx};
  IRBuilder Builder(&M);

  auto *F = Builder.createFunction(
      "testProperties", Function::DefinitionKind::ES5Function, true);
  auto *O = Builder.createJSDynamicParam(F, "object");
  auto *P = Builder.createJSDynamicParam(F, "property");

  auto *Entry = Builder.createBasicBlock(F);
  Builder.setInsertionBlock(Entry);

  auto *V = Builder.createLoadPropertyInst(O, P);

  auto *T = Builder.createLoadPropertyInst(O, "some");

  Builder.createStorePropertyInst(Builder.getLiteralNumber(10), O, P);
  auto *G =
      Builder.createStorePropertyInst(Builder.getLiteralNumber(10), O, "ten");
  Builder.createStorePropertyInst(T, O, "ten");

  T->replaceAllUsesWith(Builder.getLiteralUndefined());
  T->eraseFromParent();

  // Remove G once we leave the scope.
  IRBuilder::InstructionDestroyer destroyer;
  destroyer.add(G);

  Builder.createReturnInst(V);
}

} // end anonymous namespace
