/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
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
  EXPECT_EQ(F->getReturnType(), Type::createNumber())
      << "callee return type: " << typeStr(tc, F->getReturnType());
  EXPECT_EQ(call->getType(), Type::createNumber())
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

} // namespace
