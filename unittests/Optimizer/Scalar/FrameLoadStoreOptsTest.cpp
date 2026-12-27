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

#include "llvh/Support/raw_ostream.h"

#include "gtest/gtest.h"

using namespace hermes;

namespace {

/// If the scope of a variable is a Phi, the new stack location must come after
/// all Phis of the block, and not only after that one.
TEST(FrameLoadStoreOptsTest, ScopeIsPhi) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);

  Function *F = builder.createTopLevelFunction("global", true);
  VariableScope *VS = builder.createVariableScope(nullptr);
  Variable *var = builder.createVariable(
      VS, "x", Type::createAnyType(), /* hidden */ false);

  BasicBlock *entry = builder.createBasicBlock(F);
  BasicBlock *left = builder.createBasicBlock(F);
  BasicBlock *right = builder.createBasicBlock(F);
  BasicBlock *join = builder.createBasicBlock(F);

  builder.setInsertionBlock(entry);
  builder.createCondBranchInst(
      builder.createTryLoadGlobalPropertyInst(builder.createIdentifier("cond")),
      left,
      right);
  builder.setInsertionBlock(left);
  auto *leftScope =
      builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  builder.createBranchInst(join);
  builder.setInsertionBlock(right);
  auto *rightScope =
      builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  builder.createBranchInst(join);

  builder.setInsertionBlock(join);
  PhiInst *scope =
      builder.createPhiInst({leftScope, rightScope}, {left, right});
  PhiInst *value = builder.createPhiInst(
      {builder.getLiteralNumber(1.5), builder.getLiteralNumber(2.5)},
      {left, right});
  builder.createStoreFrameInst(scope, value, var);
  builder.createReturnInst(builder.createLoadFrameInst(scope, var));
  ASSERT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("FrameLoadStoreOptsTest");
  PM.addFrameLoadStoreOpts();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  // The load was replaced, so the stack location exists.
  auto it = join->begin();
  EXPECT_EQ(&*it++, scope);
  EXPECT_EQ(&*it++, value);
  EXPECT_TRUE(llvh::isa<AllocStackInst>(&*it));
}

} // namespace
