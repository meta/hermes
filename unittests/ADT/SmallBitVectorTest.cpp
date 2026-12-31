/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "llvh/ADT/SmallBitVector.h"

#include "gtest/gtest.h"

#include <vector>

namespace {

/// \return the index of the first bit in [begin, end) that is equal to
/// \p value, or -1.
int firstIn(
    const std::vector<bool> &bits,
    unsigned begin,
    unsigned end,
    bool value) {
  for (unsigned i = begin; i < end; ++i) {
    if (bits[i] == value)
      return i;
  }
  return -1;
}

/// \return the index of the last bit in [0, end) that is equal to \p value, or
/// -1.
int lastBefore(const std::vector<bool> &bits, unsigned end, bool value) {
  for (unsigned i = end; i > 0; --i) {
    if (bits[i - 1] == value)
      return i - 1;
  }
  return -1;
}

/// \return a vector with the given bits. If \p shrunk, it was larger before, so
/// its bits are on the heap whatever its size is now.
llvh::SmallBitVector makeVector(const std::vector<bool> &bits, bool shrunk) {
  // Shrink a vector that is full of ones, which must not become visible again.
  llvh::SmallBitVector vec(shrunk ? 200 : bits.size(), true);
  vec.resize(bits.size());
  for (unsigned i = 0; i < bits.size(); ++i)
    vec[i] = bits[i];
  return vec;
}

/// Compare all search functions with a search bit by bit.
void checkSearch(const std::vector<bool> &bits) {
  const unsigned size = bits.size();
  for (bool shrunk : {false, true}) {
    SCOPED_TRACE(shrunk ? "shrunk" : "not shrunk");
    const llvh::SmallBitVector vec = makeVector(bits, shrunk);
    EXPECT_EQ(firstIn(bits, 0, size, true), vec.find_first());
    EXPECT_EQ(lastBefore(bits, size, true), vec.find_last());
    EXPECT_EQ(firstIn(bits, 0, size, false), vec.find_first_unset());
    EXPECT_EQ(lastBefore(bits, size, false), vec.find_last_unset());
    EXPECT_EQ(lastBefore(bits, size, true), vec.find_prev(size));
    for (unsigned i = 0; i < size; ++i) {
      SCOPED_TRACE(::testing::Message() << "from bit " << i);
      EXPECT_EQ(firstIn(bits, i + 1, size, true), vec.find_next(i));
      EXPECT_EQ(firstIn(bits, i + 1, size, false), vec.find_next_unset(i));
      EXPECT_EQ(lastBefore(bits, i, true), vec.find_prev(i));
    }
  }
}

// The sizes include all that are stored inline, and some that are not.
TEST(SmallBitVectorTest, SearchTest) {
  for (unsigned size = 0; size <= 70; ++size) {
    SCOPED_TRACE(::testing::Message() << "size " << size);
    checkSearch(std::vector<bool>(size, false));
    checkSearch(std::vector<bool>(size, true));
    std::vector<bool> everyThird(size);
    for (unsigned i = 0; i < size; ++i) {
      SCOPED_TRACE(::testing::Message() << "only bit " << i << " differs");
      std::vector<bool> bits(size, false);
      bits[i] = true;
      checkSearch(bits);
      bits.flip();
      checkSearch(bits);
      everyThird[i] = i % 3 == 0;
    }
    checkSearch(everyThird);
  }
}

} // namespace
