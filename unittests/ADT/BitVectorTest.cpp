/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "llvh/ADT/BitVector.h"
#include "llvh/Support/MathExtras.h"

#include "gtest/gtest.h"

#include <vector>

namespace {

// The masks have no bits or all bits set at the limits. The sizes are volatile
// so that the compiler generates the general code.
TEST(BitVectorTest, MaskLimitsTest) {
  volatile unsigned n0 = 0, n1 = 1, n32 = 32, n64 = 64;
  EXPECT_EQ(0u, llvh::maskTrailingOnes<uint32_t>(n0));
  EXPECT_EQ(1u, llvh::maskTrailingOnes<uint32_t>(n1));
  EXPECT_EQ(~uint32_t(0), llvh::maskTrailingOnes<uint32_t>(n32));
  EXPECT_EQ(0u, llvh::maskTrailingOnes<uint64_t>(n0));
  EXPECT_EQ(1u, llvh::maskTrailingOnes<uint64_t>(n1));
  EXPECT_EQ(~uint64_t(0), llvh::maskTrailingOnes<uint64_t>(n64));
}

// A search that starts at the first bit of a word must not skip the word. The
// words have 32 or 64 bits.
TEST(BitVectorTest, SetBitsAcrossWordsTest) {
  const std::vector<unsigned> expected = {
      0, 31, 32, 33, 63, 64, 65, 95, 96, 127, 128, 130};
  llvh::BitVector bits(131);
  for (unsigned i : expected)
    bits.set(i);

  std::vector<unsigned> found;
  for (unsigned i : bits.set_bits())
    found.push_back(i);
  EXPECT_EQ(expected, found);

  bits.flip();
  found.clear();
  for (int i = bits.find_first_unset(); i != -1; i = bits.find_next_unset(i))
    found.push_back(i);
  EXPECT_EQ(expected, found);
}

} // namespace
