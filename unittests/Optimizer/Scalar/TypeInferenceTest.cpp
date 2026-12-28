/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRVerifier.h"
#include "hermes/Optimizer/PassManager/PassManager.h"

#include "gtest/gtest.h"

#include "llvh/Support/raw_ostream.h"

using namespace hermes;

namespace {

/// Print \p t for a failure message; gtest streams to std::ostream, which
/// cannot take a PrintedType.
std::string typeStr(const TypeContext &tc, Type t) {
  std::string s;
  llvh::raw_string_ostream os(s);
  os << tc.fmt(t);
  return os.str();
}

/// TypeInference runs before LowerCalls in every compiler pipeline, so no
/// compiler pipeline hands it an HBCCallWithArgCountInst. Building the IR
/// directly is the only way to reach that case.
TEST(TypeInferenceTest, HBCCallWithArgCountTakesCalleeReturnType) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *F = builder.createFunction(
      "callee", Function::DefinitionKind::ES5Function, true);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  builder.createReturnInst(builder.getLiteralNumber(1));

  auto *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *call = builder.createHBCCallWithArgCount(
      builder.getLiteralUndefined(),
      F,
      false,
      builder.getEmptySentinel(),
      builder.getLiteralUndefined(),
      builder.getLiteralNumber(1),
      builder.getLiteralUndefined(),
      {});
  builder.createReturnInst(call);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  TypeContext &tc = M.getTypeContext();
  EXPECT_EQ(F->getReturnType(), Type::createUInt31())
      << "callee return type: " << typeStr(tc, F->getReturnType());
  EXPECT_EQ(call->getType(), Type::createUInt31())
      << "call type: " << typeStr(tc, call->getType());
}

/// TypeInference narrows each instruction by the type it had before the pass,
/// so a CreateClassInst built by IRBuilder keeps its code's type in every
/// compiler pipeline whether or not inference derives it. Widening that type
/// to object first is the only way to observe that inference derives the
/// class constructor's type from its code, untypedFunction for untyped code.
TEST(TypeInferenceTest, CreateClassTakesTypeFromCode) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *K = builder.createFunction(
      "K", Function::DefinitionKind::ES6BaseConstructor, true);
  builder.setInsertionBlock(builder.createBasicBlock(K));
  builder.createReturnInst(builder.getLiteralUndefined());

  auto *top = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(top));
  auto *scope = builder.createCreateScopeInst(
      builder.createVariableScope(nullptr), builder.getEmptySentinel());
  auto *homeObject =
      builder.createAllocStackInst("homeObject", Type::createObject());
  auto *cls = builder.createCreateClassInst(
      scope, K, builder.getEmptySentinel(), homeObject);
  cls->setType(Type::createObject());
  builder.createReturnInst(cls);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  TypeContext &tc = M.getTypeContext();
  EXPECT_EQ(cls->getType(), tc.createUntypedFunction(false, false))
      << "class type: " << typeStr(tc, cls->getType());
}

/// A cast that no value can pass gets its type from before the pass, even if
/// that is known only after the reset step at the end of inference: here the
/// operand of the cast is the result of a call that never returns, which has no
/// type until then.
TEST(TypeInferenceTest, CastOfResultOfNoReturnFunction) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *callee = builder.createFunction(
      "callee", Function::DefinitionKind::ES5Function, true);
  callee->setReturnType(Type::createString());
  builder.setInsertionBlock(builder.createBasicBlock(callee));
  builder.createThrowInst(builder.getLiteralNumber(1));

  auto *caller = builder.createFunction(
      "caller", Function::DefinitionKind::ES5Function, true);
  builder.setInsertionBlock(builder.createBasicBlock(caller));
  auto *call = builder.createCallInst(
      builder.getLiteralUndefined(),
      callee,
      /* calleeIsAlwaysClosure */ true,
      builder.getEmptySentinel(),
      builder.getLiteralUndefined(),
      builder.getLiteralUndefined(),
      {});
  auto *cast = builder.createCheckedTypeCastInst(call, Type::createNumber());
  builder.createReturnInst(cast);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  TypeContext &tc = M.getTypeContext();
  ASSERT_EQ(call->getType(), Type::createString())
      << "call type: " << typeStr(tc, call->getType());
  EXPECT_EQ(cast->getType(), Type::createNumber())
      << "cast type: " << typeStr(tc, cast->getType());
}

/// An instruction with an output has a type after the pass, even if its value
/// never exists, so that nothing can be inferred for it: here the only value in
/// the stack slot is one that was loaded from it. The types come from before
/// the pass.
TEST(TypeInferenceTest, StackSlotOfOwnLoad) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *f =
      builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  auto *entry = builder.createBasicBlock(f);
  auto *loop = builder.createBasicBlock(f);
  auto *exit = builder.createBasicBlock(f);

  builder.setInsertionBlock(entry);
  auto *slot = builder.createAllocStackInst("s", Type::createAnyType());
  auto *load = builder.createLoadStackInst(slot);
  builder.createStoreStackInst(load, slot);
  builder.createBranchInst(loop);
  builder.setInsertionBlock(loop);
  // Nothing is known about a phi of such a value and itself either.
  auto *phi = builder.createPhiInst({load}, {entry});
  phi->addEntry(phi, loop);
  auto *cast = builder.createCheckedTypeCastInst(phi, Type::createNumber());
  auto *neg =
      builder.createUnaryOperatorInst(phi, ValueKind::UnaryMinusInstKind);
  builder.createCondBranchInst(cast, loop, exit);
  builder.setInsertionBlock(exit);
  builder.createReturnInst(neg);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  TypeContext &tc = M.getTypeContext();
  EXPECT_EQ(slot->getType(), Type::createAnyType())
      << typeStr(tc, slot->getType());
  EXPECT_EQ(load->getType(), slot->getType()) << typeStr(tc, load->getType());
  EXPECT_EQ(phi->getType(), Type::createAnyType())
      << typeStr(tc, phi->getType());
  EXPECT_EQ(cast->getType(), Type::createNumber())
      << typeStr(tc, cast->getType());
  // This one is inferred from that of its operand.
  EXPECT_EQ(neg->getType(), Type::createNumeric())
      << typeStr(tc, neg->getType());
}

/// Calls without a type are also found if no other instruction uses them, or
/// only a phi that has a type from its other input. Here their target has no
/// return type.
TEST(TypeInferenceTest, UnusedCallsThatNeverReturn) {
  for (bool usedByPhi : {false, true}) {
    auto context = std::make_shared<Context>();
    Module M(context);
    IRBuilder builder(&M);

    auto *callee = builder.createFunction(
        "callee", Function::DefinitionKind::ES5Function, true);
    callee->setReturnType(Type::createNoType());
    builder.setInsertionBlock(builder.createBasicBlock(callee));
    builder.createThrowInst(builder.getLiteralNumber(1));

    auto *caller = builder.createFunction(
        "caller", Function::DefinitionKind::ES5Function, true);
    auto *entry = builder.createBasicBlock(caller);
    auto *loop = builder.createBasicBlock(caller);
    auto *exit = builder.createBasicBlock(caller);
    builder.setInsertionBlock(entry);
    builder.createBranchInst(loop);
    builder.setInsertionBlock(loop);
    auto *phi = builder.createPhiInst({builder.getLiteralNumber(1)}, {entry});
    auto *call = builder.createCallInst(
        builder.getLiteralUndefined(),
        callee,
        /* calleeIsAlwaysClosure */ true,
        builder.getEmptySentinel(),
        builder.getLiteralUndefined(),
        builder.getLiteralUndefined(),
        {});
    phi->addEntry(
        usedByPhi ? (Value *)call : builder.getLiteralNumber(2), loop);
    builder.createCondBranchInst(phi, loop, exit);
    builder.setInsertionBlock(exit);
    builder.createReturnInst(builder.getLiteralUndefined());

    PassManager PM("TypeInferenceTest");
    PM.addTypeInference();
    PM.run(&M);

    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
    EXPECT_FALSE(call->getType().isNoType()) << "used by phi: " << usedByPhi;
  }
}

/// The type of a call from before the pass and the return type of its target
/// can have no value in common, because the call never returns, or because a
/// cast of the function from `any` was wrong. The call keeps its type. Only in
/// the first case does the caller not return either.
TEST(TypeInferenceTest, CallWithTypeDisjointFromReturnType) {
  for (bool returns : {false, true}) {
    auto context = std::make_shared<Context>();
    Module M(context);
    IRBuilder builder(&M);

    auto *callee = builder.createFunction(
        "callee", Function::DefinitionKind::ES5Function, true);
    callee->setReturnType(Type::createString());
    builder.setInsertionBlock(builder.createBasicBlock(callee));
    if (returns)
      builder.createReturnInst(builder.getLiteralString("s"));
    else
      builder.createThrowInst(builder.getLiteralNumber(1));

    auto *caller = builder.createFunction(
        "caller", Function::DefinitionKind::ES5Function, true);
    builder.setInsertionBlock(builder.createBasicBlock(caller));
    auto *call = builder.createCallInst(
        builder.getLiteralUndefined(),
        callee,
        /* calleeIsAlwaysClosure */ true,
        builder.getEmptySentinel(),
        builder.getLiteralUndefined(),
        builder.getLiteralUndefined(),
        {});
    call->setType(Type::createNumber());
    auto *neg =
        builder.createUnaryOperatorInst(call, ValueKind::UnaryMinusInstKind);
    builder.createReturnInst(neg);

    PassManager PM("TypeInferenceTest");
    PM.addTypeInference();
    PM.run(&M);

    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
    TypeContext &tc = M.getTypeContext();
    EXPECT_EQ(call->getType(), Type::createNumber())
        << typeStr(tc, call->getType());
    EXPECT_EQ(neg->getType(), Type::createNumber())
        << typeStr(tc, neg->getType());
    EXPECT_EQ(caller->getAttributes(&M).noReturn, !returns);
  }
}

/// An FModuloInst has no type while its dividend has none, unlike the other
/// FBinaryMathInsts, whose type is fixed. So a function that returns only the
/// remainder of a value that never exists is known not to return. In the end
/// the FModuloInst has its type from before the pass.
TEST(TypeInferenceTest, ModuloOfCallThatNeverReturns) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *callee = builder.createFunction(
      "callee", Function::DefinitionKind::ES5Function, true);
  callee->setReturnType(Type::createNumber());
  builder.setInsertionBlock(builder.createBasicBlock(callee));
  builder.createThrowInst(builder.getLiteralNumber(1));

  auto *caller = builder.createFunction(
      "caller", Function::DefinitionKind::ES5Function, true);
  builder.setInsertionBlock(builder.createBasicBlock(caller));
  auto *call = builder.createCallInst(
      builder.getLiteralUndefined(),
      callee,
      /* calleeIsAlwaysClosure */ true,
      builder.getEmptySentinel(),
      builder.getLiteralUndefined(),
      builder.getLiteralUndefined(),
      {});
  call->setType(Type::createNumber());
  auto *mod = builder.createFBinaryMathInst(
      ValueKind::FModuloInstKind, call, builder.getLiteralNumber(1000));
  builder.createReturnInst(mod);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  TypeContext &tc = M.getTypeContext();
  EXPECT_EQ(call->getType(), Type::createNumber())
      << typeStr(tc, call->getType());
  EXPECT_EQ(mod->getType(), Type::createNumber())
      << typeStr(tc, mod->getType());
  EXPECT_TRUE(caller->getAttributes(&M).noReturn);
}

/// An FModuloInst has a type in the end even if nothing is known about its
/// dividend until the types from before the pass are restored.
TEST(TypeInferenceTest, ModuloOfOwnStackSlot) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  auto *f =
      builder.createFunction("f", Function::DefinitionKind::ES5Function, true);
  builder.setInsertionBlock(builder.createBasicBlock(f));
  auto *slot = builder.createAllocStackInst("s", Type::createNumber());
  auto *load = builder.createLoadStackInst(slot);
  auto *mod = builder.createFBinaryMathInst(
      ValueKind::FModuloInstKind, load, builder.getLiteralNumber(1000));
  builder.createStoreStackInst(mod, slot);
  builder.createReturnInst(mod);

  PassManager PM("TypeInferenceTest");
  PM.addTypeInference();
  PM.run(&M);

  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  TypeContext &tc = M.getTypeContext();
  EXPECT_EQ(mod->getType(), Type::createNumber())
      << typeStr(tc, mod->getType());
}

} // namespace
