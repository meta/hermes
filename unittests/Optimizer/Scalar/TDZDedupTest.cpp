/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/IR.h"
#include "hermes/IR/IRBuilder.h"
#include "hermes/IR/IRVerifier.h"
#include "hermes/IR/Instrs.h"
#include "hermes/Optimizer/PassManager/PassManager.h"

#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/raw_ostream.h"

#include "gtest/gtest.h"

using namespace hermes;

namespace {

/// \return the number of ThrowIfInst in \p F.
unsigned countChecks(Function *F) {
  unsigned count = 0;
  for (BasicBlock &BB : *F) {
    for (Instruction &I : BB) {
      if (llvh::isa<ThrowIfInst>(&I))
        ++count;
    }
  }
  return count;
}

/// Store \p invalid, and then a number if \p storeNumber is true, to a location
/// that can hold a value of type \p invalid, which is "empty" or "uninit". Then
/// check a load of it for that type.
/// \param onStack use a stack location, and not a variable.
/// \return true if the check is still there after TDZDedup.
bool checkStays(Type invalid, bool onStack, bool storeNumber) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Type locType = M.getTypeContext().unionTy(Type::createNumber(), invalid);

  Function *F = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(F));

  llvh::SmallVector<Value *, 2> stored;
  if (invalid.isEmptyType())
    stored.push_back(builder.getLiteralEmpty());
  else
    stored.push_back(builder.getLiteralUninit());
  if (storeNumber)
    stored.push_back(builder.getLiteralNumber(1.5));

  Value *load;
  if (onStack) {
    auto *loc = builder.createAllocStackInst("x", locType);
    for (Value *value : stored)
      builder.createStoreStackInst(value, loc);
    load = builder.createLoadStackInst(loc);
  } else {
    VariableScope *VS = builder.createVariableScope(nullptr);
    Variable *var =
        builder.createVariable(VS, "x", locType, /* hidden */ false);
    auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
    for (Value *value : stored)
      builder.createStoreFrameInst(scope, value, var);
    load = builder.createLoadFrameInst(scope, var);
  }
  builder.createReturnInst(builder.createThrowIfInst(load, invalid));
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  return countChecks(F) != 0;
}

/// A store of "empty" or "uninit" does not initialize a location, and a store
/// of a number does. IRGen stores "empty" to variables, and
/// ObjectStackPromotion stores "uninit" to the stack. Nothing stores "uninit"
/// to a variable, so the IR is built here.
TEST(TDZDedupTest, StoreOfUninitialized) {
  for (Type invalid : {Type::createEmpty(), Type::createUninit()}) {
    for (bool onStack : {false, true}) {
      SCOPED_TRACE(invalid.isEmptyType() ? "empty" : "uninit");
      SCOPED_TRACE(onStack ? "stack" : "frame");
      EXPECT_TRUE(checkStays(invalid, onStack, false));
      EXPECT_FALSE(checkStays(invalid, onStack, true));
    }
  }
}

/// If a value can be "empty" or "uninit", a check for "empty" does not make a
/// check for both redundant. IRGen has no such values, so the IR is built here.
TEST(TDZDedupTest, CheckForEmptyOnly) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  Function *F = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  auto *loc = builder.createAllocStackInst(
      "x",
      M.getTypeContext().unionTy(
          Type::createNumber(), Type::createEmptyOrUninit()));
  builder.createStoreStackInst(builder.getLiteralUninit(), loc);
  builder.createThrowIfInst(
      builder.createLoadStackInst(loc), Type::createEmpty());
  for (int i = 0; i < 2; ++i) {
    builder.createThrowIfInst(
        builder.createLoadStackInst(loc), Type::createEmptyOrUninit());
  }
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  // Only the second check for both is redundant.
  EXPECT_EQ(countChecks(F), 2u);
}

} // namespace
