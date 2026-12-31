/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "llvh/ADT/SmallBitVector.h"

#include "gtest/gtest.h"

#include <algorithm>
#include <cstdint>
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

/// Check a binary operator with operands of all kinds: of the same size or not,
/// and stored inline or on the heap. \p vecOp applies it to the vector on the
/// left, and \p bitOp to two bits.
template <typename VecOp, typename BitOp>
void checkOperator(VecOp vecOp, BitOp bitOp) {
  // 26 and 57 are the largest sizes that are stored inline, on platforms with
  // 32 and with 64 bits.
  const unsigned sizes[] = {0, 1, 10, 26, 27, 57, 58, 70};
  for (unsigned sizeA : sizes) {
    for (unsigned sizeB : sizes) {
      std::vector<bool> a(sizeA), b(sizeB);
      for (unsigned i = 0; i < sizeA; ++i)
        a[i] = i % 3 != 0;
      for (unsigned i = 0; i < sizeB; ++i)
        b[i] = i % 2 == 0;
      // The result has the larger size, and missing bits are not set.
      std::vector<bool> expected(std::max(sizeA, sizeB));
      for (unsigned i = 0; i < expected.size(); ++i)
        expected[i] = bitOp(i < sizeA && a[i], i < sizeB && b[i]);

      for (bool shrunkA : {false, true}) {
        for (bool shrunkB : {false, true}) {
          SCOPED_TRACE(
              ::testing::Message() << sizeA << (shrunkA ? " shrunk, " : ", ")
                                   << sizeB << (shrunkB ? " shrunk" : ""));
          llvh::SmallBitVector result = makeVector(a, shrunkA);
          vecOp(result, makeVector(b, shrunkB));
          ASSERT_EQ(expected.size(), result.size());
          for (unsigned i = 0; i < expected.size(); ++i)
            EXPECT_EQ(expected[i], result.test(i)) << "bit " << i;
        }
      }
    }
  }
}

TEST(SmallBitVectorTest, AndTest) {
  checkOperator(
      [](llvh::SmallBitVector &a, const llvh::SmallBitVector &b) { a &= b; },
      [](bool a, bool b) { return a && b; });
}

TEST(SmallBitVectorTest, OrTest) {
  checkOperator(
      [](llvh::SmallBitVector &a, const llvh::SmallBitVector &b) { a |= b; },
      [](bool a, bool b) { return a || b; });
}

TEST(SmallBitVectorTest, XorTest) {
  checkOperator(
      [](llvh::SmallBitVector &a, const llvh::SmallBitVector &b) { a ^= b; },
      [](bool a, bool b) { return a != b; });
}

TEST(SmallBitVectorTest, EqualityTest) {
  for (unsigned size = 0; size <= 70; ++size) {
    std::vector<bool> bits(size);
    for (unsigned i = 0; i < size; ++i)
      bits[i] = i % 3 != 0;
    std::vector<bool> longer = bits;
    longer.push_back(false);
    std::vector<bool> other = bits;
    if (size != 0)
      other.back() = !other.back();

    for (bool shrunkA : {false, true}) {
      for (bool shrunkB : {false, true}) {
        SCOPED_TRACE(
            ::testing::Message() << size << (shrunkA ? " shrunk, " : ", ")
                                 << (shrunkB ? "other shrunk" : ""));
        const llvh::SmallBitVector vec = makeVector(bits, shrunkA);
        EXPECT_TRUE(vec == makeVector(bits, shrunkB));
        EXPECT_FALSE(vec == makeVector(longer, shrunkB));
        EXPECT_EQ(size == 0, vec == makeVector(other, shrunkB));
      }
    }
  }
}

/// Check a function that takes a mask, for masks that cover all bits of the
/// vector, more, or less. \p vecOp gets the vector, the mask, and its number of
/// words. \p bitOp gets a bit of the vector and the one of the mask, if the
/// mask covers it.
template <typename VecOp, typename BitOp>
void checkMask(VecOp vecOp, BitOp bitOp) {
  for (unsigned size = 0; size <= 70; ++size) {
    const unsigned sizeInWords = (size + 31) / 32;
    for (unsigned maskWords : {0u, 1u, 2u, 3u, ~0u}) {
      // No more words than the function may read.
      std::vector<uint32_t> mask(std::min(maskWords, sizeInWords));
      for (unsigned i = 0; i < mask.size(); ++i)
        mask[i] = 0x9669a55a >> i;
      std::vector<bool> bits(size), expected(size);
      for (unsigned i = 0; i < size; ++i) {
        bits[i] = i % 3 != 0;
        expected[i] = i / 32 < mask.size()
            ? bitOp(bits[i], (mask[i / 32] >> (i % 32)) & 1)
            : bits[i];
      }
      for (bool shrunk : {false, true}) {
        SCOPED_TRACE(
            ::testing::Message()
            << size << (shrunk ? " shrunk, " : ", ") << maskWords << " words");
        llvh::SmallBitVector vec = makeVector(bits, shrunk);
        vecOp(vec, mask.data(), maskWords);
        ASSERT_EQ(size, vec.size());
        for (unsigned i = 0; i < size; ++i)
          EXPECT_EQ(expected[i], vec.test(i)) << "bit " << i;
      }
    }
  }
}

TEST(SmallBitVectorTest, MaskTest) {
  using Vec = llvh::SmallBitVector;
  checkMask(
      [](Vec &v, const uint32_t *m, unsigned n) { v.setBitsInMask(m, n); },
      [](bool bit, bool mask) { return bit || mask; });
  checkMask(
      [](Vec &v, const uint32_t *m, unsigned n) { v.clearBitsInMask(m, n); },
      [](bool bit, bool mask) { return bit && !mask; });
  checkMask(
      [](Vec &v, const uint32_t *m, unsigned n) { v.setBitsNotInMask(m, n); },
      [](bool bit, bool mask) { return bit || !mask; });
  checkMask(
      [](Vec &v, const uint32_t *m, unsigned n) { v.clearBitsNotInMask(m, n); },
      [](bool bit, bool mask) { return bit && mask; });
}

} // namespace
