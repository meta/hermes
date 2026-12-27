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

/// Where countChecksWithReset() stores "uninit" again.
enum class Reset { None, BeforeBranch, OnOneWay, InLoop };

/// Build this function, where [R] is the place for a store of "uninit" to a
/// variable:
///   entry:  x = uninit; goto start
///   start:  [BeforeBranch]; x = 1.5; check(x); if (c) goto then else goto join
///   then:   [OnOneWay]; goto join
///   join:   check(x); if (c) goto latch else goto exit
///   latch:  [InLoop]; goto join
/// \return the number of checks after TDZDedup.
unsigned countChecksWithReset(Reset reset) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Type varType =
      M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit());

  Function *F = builder.createTopLevelFunction("global", true);
  auto *entry = builder.createBasicBlock(F);
  auto *start = builder.createBasicBlock(F);
  auto *then = builder.createBasicBlock(F);
  auto *join = builder.createBasicBlock(F);
  auto *latch = builder.createBasicBlock(F);
  auto *exit = builder.createBasicBlock(F);

  builder.setInsertionBlock(entry);
  VariableScope *VS = builder.createVariableScope(nullptr);
  Variable *var = builder.createVariable(VS, "x", varType, /* hidden */ false);
  auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  auto store = [&](Value *value) {
    builder.createStoreFrameInst(scope, value, var);
  };
  auto resetIf = [&](Reset place) {
    if (reset == place)
      store(builder.getLiteralUninit());
  };
  auto check = [&]() {
    builder.createThrowIfInst(
        builder.createLoadFrameInst(scope, var), Type::createUninit());
  };
  auto *cond = builder.createTryLoadGlobalPropertyInst("c");
  store(builder.getLiteralUninit());
  builder.createBranchInst(start);

  builder.setInsertionBlock(start);
  resetIf(Reset::BeforeBranch);
  store(builder.getLiteralNumber(1.5));
  check();
  builder.createCondBranchInst(cond, then, join);

  builder.setInsertionBlock(then);
  resetIf(Reset::OnOneWay);
  builder.createBranchInst(join);

  builder.setInsertionBlock(join);
  check();
  builder.createCondBranchInst(cond, latch, exit);

  builder.setInsertionBlock(latch);
  resetIf(Reset::InLoop);
  builder.createBranchInst(join);

  builder.setInsertionBlock(exit);
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  return countChecks(F);
}

/// If a block joins two ways, and one of them makes the variable uninitialized
/// again, a check before the ways part does not make one after them redundant.
/// For JS programs without types, no pass is known to create such IR.
TEST(TDZDedupTest, ResetOnOneWay) {
  EXPECT_EQ(countChecksWithReset(Reset::None), 0u);
  EXPECT_EQ(countChecksWithReset(Reset::BeforeBranch), 0u);
  EXPECT_EQ(countChecksWithReset(Reset::OnOneWay), 1u);
  EXPECT_EQ(countChecksWithReset(Reset::InLoop), 1u);
}

/// A call in a "try" can throw after the variable became uninitialized there.
/// The only predecessor of the "catch" is the block that starts the "try".
TEST(TDZDedupTest, ResetInTry) {
  for (bool reset : {false, true}) {
    auto context = std::make_shared<Context>();
    Module M(context);
    IRBuilder builder(&M);
    Function *F = builder.createTopLevelFunction("global", true);
    auto *entry = builder.createBasicBlock(F);
    auto *body = builder.createBasicBlock(F);
    auto *handler = builder.createBasicBlock(F);

    builder.setInsertionBlock(entry);
    VariableScope *VS = builder.createVariableScope(nullptr);
    Variable *var = builder.createVariable(
        VS,
        "x",
        M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit()),
        /* hidden */ false);
    auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
    builder.createStoreFrameInst(scope, builder.getLiteralNumber(1.5), var);
    builder.createTryStartInst(body, handler);

    builder.setInsertionBlock(body);
    if (reset)
      builder.createStoreFrameInst(scope, builder.getLiteralUninit(), var);
    builder.createTryLoadGlobalPropertyInst("c");
    // Only an exception ends the loop, so there is no TryEndInst, which would
    // be a second predecessor of the handler.
    builder.createBranchInst(body);

    builder.setInsertionBlock(handler);
    builder.createCatchInst();
    builder.createThrowIfInst(
        builder.createLoadFrameInst(scope, var), Type::createUninit());
    builder.createReturnInst(builder.getLiteralUndefined());
    EXPECT_TRUE(verifyModule(M, &llvh::errs()));

    PassManager PM("TDZDedupTest");
    PM.addTDZDedup();
    PM.run(&M);
    EXPECT_TRUE(verifyModule(M, &llvh::errs()));
    EXPECT_EQ(countChecks(F), reset ? 1u : 0u);
  }
}

/// Create "old = load x; x = stored; check(old); check(load x)" and return the
/// number of checks after TDZDedup. A store before that initializes x, unless
/// \p startsUninit is true.
unsigned countChecksOfOldValue(bool startsUninit, bool storesUninit) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Function *F = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  auto *loc = builder.createAllocStackInst(
      "x",
      M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit()));
  auto store = [&](bool uninit) {
    builder.createStoreStackInst(
        uninit ? (Value *)builder.getLiteralUninit()
               : (Value *)builder.getLiteralNumber(1.5),
        loc);
  };

  store(startsUninit);
  auto *old = builder.createLoadStackInst(loc);
  store(storesUninit);
  builder.createThrowIfInst(old, Type::createUninit());
  builder.createThrowIfInst(
      builder.createLoadStackInst(loc), Type::createUninit());
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  return countChecks(F);
}

/// A check applies to the value that was loaded, and not to the location. IRGen
/// checks each value right after the load, so the IR is built here.
TEST(TDZDedupTest, StoreBetweenLoadAndCheck) {
  // The check of the old value must stay, but not that of the new one.
  EXPECT_EQ(countChecksOfOldValue(true, false), 1u);
  // The check of the new value must stay, but not that of the old one.
  EXPECT_EQ(countChecksOfOldValue(false, true), 1u);
  // The check of the old value does not make that of the new one redundant.
  EXPECT_EQ(countChecksOfOldValue(true, true), 2u);
}

/// Build this function:
///   entry:  x = uninit; old = load x; if (c) goto then else goto join
///   then:   x = 1.5; goto join
///   join:   check(load x); check(old)
/// If c is true, only the check of the old value fails.
TEST(TDZDedupTest, StoreOnOneWayBetweenLoadAndCheck) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Function *F = builder.createTopLevelFunction("global", true);
  auto *entry = builder.createBasicBlock(F);
  auto *then = builder.createBasicBlock(F);
  auto *join = builder.createBasicBlock(F);

  builder.setInsertionBlock(entry);
  auto *loc = builder.createAllocStackInst(
      "x",
      M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit()));
  builder.createStoreStackInst(builder.getLiteralUninit(), loc);
  auto *old = builder.createLoadStackInst(loc);
  builder.createCondBranchInst(
      builder.createTryLoadGlobalPropertyInst("c"), then, join);

  builder.setInsertionBlock(then);
  builder.createStoreStackInst(builder.getLiteralNumber(1.5), loc);
  builder.createBranchInst(join);

  builder.setInsertionBlock(join);
  builder.createThrowIfInst(
      builder.createLoadStackInst(loc), Type::createUninit());
  builder.createThrowIfInst(old, Type::createUninit());
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  EXPECT_EQ(countChecks(F), 2u);
}

/// Two scope operands can refer to the same scope, so a store of "uninit"
/// through one of them also affects the checks through the other one.
TEST(TDZDedupTest, ResetThroughOtherScopeOperand) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Function *F = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  VariableScope *VS = builder.createVariableScope(nullptr);
  Variable *var = builder.createVariable(
      VS,
      "x",
      M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit()),
      /* hidden */ false);
  auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  auto *sameScope = builder.createResolveScopeInst(VS, VS, scope);
  auto check = [&]() {
    builder.createThrowIfInst(
        builder.createLoadFrameInst(scope, var), Type::createUninit());
  };
  builder.createStoreFrameInst(scope, builder.getLiteralNumber(1.5), var);
  check();
  builder.createStoreFrameInst(sameScope, builder.getLiteralUninit(), var);
  check();
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  EXPECT_EQ(countChecks(F), 1u);
}

/// A reset in one block does not affect a block that does not come after it:
/// in each of them, the check of the old value makes the other one redundant.
TEST(TDZDedupTest, ResetInSibling) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  Function *F = builder.createTopLevelFunction("global", true);
  auto *entry = builder.createBasicBlock(F);
  auto *left = builder.createBasicBlock(F);
  auto *right = builder.createBasicBlock(F);

  builder.setInsertionBlock(entry);
  auto *loc = builder.createAllocStackInst(
      "x",
      M.getTypeContext().unionTy(Type::createNumber(), Type::createUninit()));
  builder.createStoreStackInst(builder.getLiteralUninit(), loc);
  auto *old = builder.createLoadStackInst(loc);
  builder.createCondBranchInst(
      builder.createTryLoadGlobalPropertyInst("c"), left, right);
  for (BasicBlock *BB : {left, right}) {
    builder.setInsertionBlock(BB);
    builder.createThrowIfInst(old, Type::createUninit());
    builder.createThrowIfInst(
        builder.createLoadStackInst(loc), Type::createUninit());
    builder.createStoreStackInst(builder.getLiteralUninit(), loc);
    builder.createReturnInst(builder.getLiteralUndefined());
  }
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("TDZDedupTest");
  PM.addTDZDedup();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  EXPECT_EQ(countChecks(F), 2u);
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
