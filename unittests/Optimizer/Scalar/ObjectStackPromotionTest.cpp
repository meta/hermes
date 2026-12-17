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

/// \return whether \p F has an instruction of kind \p T.
template <typename T>
bool hasInst(Function *F) {
  for (BasicBlock &BB : *F) {
    for (Instruction &I : BB) {
      if (llvh::isa<T>(&I))
        return true;
    }
  }
  return false;
}

/// ObjectStackPromotion follows a chain of trusted narrows from the
/// allocation. The IR is that of `chain` in
/// test/Optimizer/flow/object-stack-promotion-narrow.js before promotion, as
/// IRGen emitted it while IR exact-object fields had no variance: the literal
/// {x: n, y: 2} narrowed to exactObject(x: number, y: number), narrowed again
/// to exactObject(x: string|number, y: number) for a binding whose readonly x
/// is wider, and its fields read through the second narrow. Since IR fields
/// have variance, the binding's type is a supertype and IRGen emits no narrow
/// of a narrow, so the IR is built here. Mutation: collectObjectAliases
/// collects only the narrows of the allocation itself.
TEST(ObjectStackPromotionTest, FollowsTrustedNarrowChain) {
  auto context = std::make_shared<Context>();
  Module M(context);
  IRBuilder builder(&M);
  TypeContext &tc = M.getTypeContext();
  Type num = Type::createNumber();
  Type numOrStr = tc.unionTy(num, Type::createString());
  Identifier x = builder.createIdentifier("x");
  Identifier y = builder.createIdentifier("y");
  LiteralString *xKey = builder.getLiteralString("x");
  LiteralString *yKey = builder.getLiteralString("y");

  Function *F = builder.createFunction(
      "chain", Function::DefinitionKind::ES5Function, true);
  JSDynamicParam *n = builder.createJSDynamicParam(F, "n");
  n->setType(num);
  builder.setInsertionBlock(builder.createBasicBlock(F));
  auto *alloc = builder.createAllocTypedObjectInst(
      {{xKey, builder.createLoadParamInst(n)},
       {yKey, builder.getLiteralNumber(2)}},
      builder.getEmptySentinel());
  auto *narrow = builder.createUnionNarrowTrustedInst(
      alloc, tc.createExactObject({{x, num}, {y, num}}));
  auto *wider = builder.createUnionNarrowTrustedInst(
      narrow, tc.createExactObject({{x, numOrStr}, {y, num}}));
  auto *loadX = builder.createPrLoadInst(wider, 0, xKey, numOrStr);
  auto *loadY = builder.createPrLoadInst(wider, 1, yKey, num);
  builder.createReturnInst(builder.createBinaryOperatorInst(
      loadX, loadY, ValueKind::BinaryAddInstKind));

  PassManager PM("ObjectStackPromotionTest");
  PM.addObjectStackPromotion();
  PM.run(&M);

  EXPECT_FALSE(hasInst<AllocTypedObjectInst>(F));
  // The loads through the second narrow are replaced too. Stop otherwise:
  // they would read a narrow whose operand, the first, was destroyed.
  ASSERT_FALSE(hasInst<PrLoadInst>(F));
  EXPECT_TRUE(verifyModule(M, &llvh::errs()));
}

} // namespace
