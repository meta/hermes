/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/IR/IntegerBound.h"

#include "gtest/gtest.h"

#include <limits>

using namespace hermes;

namespace {

constexpr uint64_t kMax = uint64_t{1} << 53;

TEST(IntegerBoundTest, Limit) {
  EXPECT_FALSE(IntegerBound{});
  EXPECT_FALSE(IntegerBound{kMax + 1});
  EXPECT_FALSE(IntegerBound{UINT64_MAX});
  ASSERT_TRUE(IntegerBound{kMax});
  EXPECT_EQ(kMax, IntegerBound{kMax}.getMagnitude());
}

TEST(IntegerBoundTest, Of) {
  EXPECT_EQ(0u, IntegerBound::of(-0.0).getMagnitude());
  EXPECT_EQ(5u, IntegerBound::of(5).getMagnitude());
  EXPECT_EQ(5u, IntegerBound::of(-5).getMagnitude());
  EXPECT_EQ(kMax, IntegerBound::of(-double(kMax)).getMagnitude());
  EXPECT_FALSE(IntegerBound::of(double(kMax) + 2));
  EXPECT_FALSE(IntegerBound::of(1e300));
  EXPECT_FALSE(IntegerBound::of(-0.5));
  EXPECT_FALSE(IntegerBound::of(std::numeric_limits<double>::infinity()));
  EXPECT_FALSE(IntegerBound::of(std::numeric_limits<double>::quiet_NaN()));
}

TEST(IntegerBoundTest, Sum) {
  IntegerBound max{kMax - 1};
  ASSERT_TRUE(IntegerBound::sum(max, IntegerBound{1}));
  EXPECT_EQ(kMax, IntegerBound::sum(max, IntegerBound{1}).getMagnitude());
  EXPECT_FALSE(IntegerBound::sum(max, IntegerBound{2}));
  EXPECT_FALSE(IntegerBound::sum(IntegerBound{}, IntegerBound{0}));
  EXPECT_FALSE(IntegerBound::sum(IntegerBound{0}, IntegerBound{}));
}

TEST(IntegerBoundTest, Product) {
  const uint64_t k2To31 = uint64_t{1} << 31;
  const uint64_t k2To22 = uint64_t{1} << 22;
  IntegerBound a{k2To31};
  ASSERT_TRUE(IntegerBound::product(a, IntegerBound{k2To22}));
  EXPECT_EQ(
      kMax, IntegerBound::product(a, IntegerBound{k2To22}).getMagnitude());
  EXPECT_FALSE(IntegerBound::product(a, IntegerBound{k2To22 + 1}));
  // The product is 2^64, which is 0 in 64 bits.
  IntegerBound b{uint64_t{1} << 32};
  EXPECT_FALSE(IntegerBound::product(b, b));

  ASSERT_TRUE(IntegerBound::product(IntegerBound{0}, IntegerBound{kMax}));
  EXPECT_EQ(
      0u,
      IntegerBound::product(IntegerBound{kMax}, IntegerBound{0})
          .getMagnitude());
  EXPECT_FALSE(IntegerBound::product(IntegerBound{}, IntegerBound{0}));
  EXPECT_FALSE(IntegerBound::product(IntegerBound{0}, IntegerBound{}));
}

} // namespace
