/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Sema/FlowRelation.h"

#include "FlowTypeBuilder.h"

#include "gtest/gtest.h"

using namespace hermes;
using hermes::flow::FlowRelation;
using hermes::unittest::FlowTypeBuilder;

namespace {

TEST(FlowRelationTest, CallableWithoutChecker) {
  flow::FlowContext fc;
  FlowTypeBuilder b{fc};
  FlowRelation relation{fc};

  EXPECT_TRUE(relation.canAFlowIntoB(b.number(), b.any()).canFlowWithoutCast());

  FlowRelation::CanFlowResult anyIntoNumber =
      relation.canAFlowIntoB(b.any(), b.number());
  EXPECT_TRUE(anyIntoNumber.canFlow);
  EXPECT_TRUE(anyIntoNumber.needCheckedCast);

  flow::Type *numberOrString = b.unionOf({b.number(), b.string()});
  // (x: number | string) => number
  flow::Type *wideParam = b.fn(b.number(), {b.param(numberOrString)});
  // (x: number) => number | string
  flow::Type *wideReturn = b.fn(numberOrString, {b.param(b.number())});
  EXPECT_TRUE(
      relation.canAFlowIntoB(wideParam, wideReturn).canFlowWithoutCast());
  EXPECT_FALSE(relation.canAFlowIntoB(wideReturn, wideParam).canFlow);

  // (x: number) => void into (x: number, y: number) => void
  FlowRelation::CanFlowResult addParam = relation.canAFlowIntoB(
      b.fn(b.voidTy(), {b.param(b.number())}),
      b.fn(b.voidTy(), {b.param(b.number()), b.param(b.number())}));
  EXPECT_TRUE(addParam.canFlow);
  EXPECT_TRUE(addParam.needCheckedCast);

  EXPECT_FALSE(
      relation.canAFlowIntoB(b.array(b.number()), b.array(numberOrString))
          .canFlow);
}

} // namespace
