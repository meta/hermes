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

/// Promote a stack location of type \p type, or that type and "uninit" if
/// \p orUninit is true, that is only stored to after it is loaded.
/// \param legacy use Mem2Reg, and not SimpleMem2Reg.
/// \param check called with the value that replaces the load.
void promoteLoadWithoutStore(
    Type type,
    bool orUninit,
    bool legacy,
    llvh::function_ref<void(Value *)> check) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  if (orUninit)
    type = M.getTypeContext().unionTy(type, Type::createUninit());
  Function *F = builder.createTopLevelFunction("global", true);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  VariableScope *VS = builder.createVariableScope(nullptr);
  auto *scope = builder.createCreateScopeInst(VS, builder.getEmptySentinel());
  auto *loc = builder.createAllocStackInst("x", type);
  auto *user = builder.createStoreFrameInst(
      scope,
      builder.createLoadStackInst(loc),
      builder.createVariable(VS, "user", type, /* hidden */ false));
  builder.createStoreStackInst(builder.getLiteralNumber(1.5), loc);
  builder.createReturnInst(builder.getLiteralUndefined());
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));

  PassManager PM("Mem2RegTest");
  if (legacy)
    PM.addMem2Reg();
  else
    PM.addSimpleMem2Reg();
  PM.run(&M);
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
  check(user->getValue());
}

/// If no store comes before the load, the value must still have the type of the
/// location.
TEST(Mem2RegTest, LoadWithoutStore) {
  for (bool legacy : {false, true}) {
    SCOPED_TRACE(legacy ? "Mem2Reg" : "SimpleMem2Reg");
    promoteLoadWithoutStore(
        Type::createAnyType(), false, legacy, [](Value *value) {
          EXPECT_TRUE(llvh::isa<LiteralUndefined>(value));
        });
    promoteLoadWithoutStore(
        Type::createNumber(), true, legacy, [](Value *value) {
          EXPECT_TRUE(llvh::isa<LiteralUninit>(value));
        });
    promoteLoadWithoutStore(
        Type::createNumber(), false, legacy, [](Value *value) {
          EXPECT_TRUE(llvh::isa<UnionNarrowTrustedInst>(value));
          EXPECT_TRUE(value->getType().isNumberType());
        });
  }
}

} // namespace
