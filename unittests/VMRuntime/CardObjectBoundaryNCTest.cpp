/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/sh_config.h"

#if HERMESVM_GCKIND != _HERMESVM_GCVALUE_MALLOC

#include "gtest/gtest.h"

#include "hermes/VM/AlignedHeapSegment.h"
#include "hermes/VM/GCCell.h"
#include "hermes/VM/StorageProvider.h"

using namespace hermes::vm;

namespace {

struct CardObjectBoundaryNCTest : public ::testing::Test {
  CardObjectBoundaryNCTest();

 protected:
  /// Simulate old-gen allocation's update of card boundaries.
  void *alloc(size_t sz) {
    AllocResult res = segment.alloc(sz);
    EXPECT_TRUE(res.success);
    char *resPtr = reinterpret_cast<char *>(res.ptr);
    char *nextPtr = segment.level();
    if (boundary.address() < nextPtr) {
      updateBoundaries(&boundary, resPtr, nextPtr);
    }
    return res.ptr;
  }

  void updateBoundaries(
      CardBoundaryTable::Boundary *boundary,
      const char *start,
      const char *end) {
    segment.cardBoundaryTable().updateBoundaries(boundary, start, end);
  }

  CardBoundaryTable::Boundary nextBoundary(const char *level) {
    return segment.cardBoundaryTable().nextBoundary(level);
  }

  /// Describe [start, end) in the table and check every entry written,
  /// the boundary returned, and that the entries just before and after
  /// the range are not written. \pre [start, end) crosses a card boundary
  /// that is not the table's first entry.
  void checkRange(const char *start, const char *end) {
    SCOPED_TRACE(
        testing::Message() << "start offset " << (start - segment.lowLim())
                           << " size " << (end - start));
    CardBoundaryTable &table = segment.cardBoundaryTable();
    CardBoundaryTable::Boundary b = table.nextBoundary(start);
    ASSERT_LT(b.address(), end);
    const size_t first = b.index();
    const char *firstAddr = b.address();
    // The cards that start in [firstAddr, end), counted by stepping card
    // by card, independently of the arithmetic in updateBoundaries.
    // nextBoundary(end) is not used: at the end of the segment its
    // address is one segment past \p end.
    size_t count = 0;
    for (const char *a = firstAddr; a < end; a += CardBoundaryTable::kCardSize)
      ++count;
    const size_t lastIndex = first + count;
    const char *lastAddr = firstAddr + count * CardBoundaryTable::kCardSize;
    // Poison the range and one entry on each side of it, so that an entry
    // that is not written, or one written outside the range, is seen.
    const int8_t kPoison = 0x55;
    const bool hasSentinel = lastIndex < CardBoundaryTable::kBoundaryArraySize;
    ASSERT_GT(first, 0u);
    for (size_t i = first - 1; i < lastIndex + (hasSentinel ? 1 : 0); ++i)
      table.boundaries_[i] = kPoison;

    table.updateBoundaries(&b, start, end);

    EXPECT_EQ(lastIndex, b.index());
    EXPECT_EQ(lastAddr, b.address());
    EXPECT_EQ((firstAddr - start) >> LogHeapAlign, table.boundaries_[first]);
    // The entry at distance d >= 1 from the first crossed card holds
    // exponent floor(log2(d)): one entry with 0, two with 1, four with 2...
    int8_t exp = 0;
    for (size_t d = 1; d < count; ++d) {
      if (d == (size_t{2} << exp))
        ++exp;
      ASSERT_EQ(CardBoundaryTable::encodeExp(exp), table.boundaries_[first + d])
          << "distance " << d;
    }
    for (size_t d = 0; d < count; ++d) {
      ASSERT_EQ(
          reinterpret_cast<const GCCell *>(start),
          table.firstObjForCard(segment.lowLim(), segment.hiLim(), first + d))
          << "distance " << d;
    }
    EXPECT_EQ(kPoison, table.boundaries_[first - 1]);
    if (hasSentinel)
      EXPECT_EQ(kPoison, table.boundaries_[lastIndex]);
  }

  std::unique_ptr<StorageProvider> provider;
  FixedSizeHeapSegment segment;
  CardBoundaryTable::Boundary boundary;

  size_t segStartIndex;
};

CardObjectBoundaryNCTest::CardObjectBoundaryNCTest()
    : provider(StorageProvider::mmapProvider()),
      segment(std::move(FixedSizeHeapSegment::create(provider.get()).get())),
      boundary(segment.cardBoundaryTable().nextBoundary(segment.start())),
      segStartIndex(boundary.index()) {}

TEST_F(CardObjectBoundaryNCTest, NextBoundaryInitial) {
  auto actual = nextBoundary(segment.start());
  EXPECT_EQ(segment.start(), actual.address());
}

TEST_F(CardObjectBoundaryNCTest, NextBoundaryIncrement) {
  auto actual = nextBoundary(segment.start() + HeapAlign);
  EXPECT_EQ(segment.start() + CardBoundaryTable::kCardSize, actual.address());
}

TEST_F(CardObjectBoundaryNCTest, NextBoundaryOnBoundary) {
  auto actual = nextBoundary(segment.start() + CardBoundaryTable::kCardSize);
  EXPECT_EQ(segment.start() + CardBoundaryTable::kCardSize, actual.address());
}

TEST_F(CardObjectBoundaryNCTest, FirstAlloc) {
  void *res = alloc(cellSize<GCCell>());
  EXPECT_EQ(segment.start(), reinterpret_cast<char *>(res));
  EXPECT_EQ(
      res,
      segment.cardBoundaryTable().firstObjForCard(
          segment.lowLim(), segment.hiLim(), segStartIndex));
  EXPECT_EQ(segment.start() + CardBoundaryTable::kCardSize, boundary.address());
}

TEST_F(CardObjectBoundaryNCTest, CrossingSmallAlloc) {
  (void)alloc(cellSize<GCCell>());
  void *res1 = alloc(CardBoundaryTable::kCardSize);
  EXPECT_EQ(
      res1,
      segment.cardBoundaryTable().firstObjForCard(
          segment.lowLim(), segment.hiLim(), segStartIndex + 1));
  EXPECT_EQ(
      segment.start() + 2 * CardBoundaryTable::kCardSize, boundary.address());
}

TEST_F(CardObjectBoundaryNCTest, CrossingSmallAllocAtCardStart) {
  // Do an alloc to get to the start of the next card.
  (void)alloc(CardBoundaryTable::kCardSize);
  void *res = alloc(cellSize<GCCell>());
  EXPECT_EQ(
      reinterpret_cast<char *>(res),
      segment.cardBoundaryTable().indexToAddress(
          segment.lowLim(), segStartIndex + 1));
  EXPECT_EQ(
      res,
      segment.cardBoundaryTable().firstObjForCard(
          segment.lowLim(), segment.hiLim(), segStartIndex + 1));
}

TEST_F(CardObjectBoundaryNCTest, CrossingLargeAlloc) {
  (void)alloc(cellSize<GCCell>());
  const size_t kNumCards = 20;
  void *res1 = alloc(kNumCards * CardBoundaryTable::kCardSize);
  EXPECT_EQ(
      segment.start() + 21 * CardBoundaryTable::kCardSize, boundary.address());
  for (size_t i = 0; i < kNumCards; i++) {
    EXPECT_EQ(
        res1,
        segment.cardBoundaryTable().firstObjForCard(
            segment.lowLim(), segment.hiLim(), segStartIndex + 1 + i));
  }
}

TEST_F(CardObjectBoundaryNCTest, ExactEntriesForRanges) {
  const size_t kCard = CardBoundaryTable::kCardSize;
  // Card-aligned address a few cards into the allocation region.
  // The smallest ranges below need eight cards of allocation region.
  ASSERT_GE(segment.hiLim() - segment.start(), ptrdiff_t(8 * kCard));
  const char *base = nextBoundary(segment.start() + 3 * kCard).address();
  const size_t maxCards = (segment.hiLim() - base) / kCard - 2;
  // A range that crosses exactly one boundary.
  checkRange(base - HeapAlign, base + HeapAlign);
  checkRange(base, base + HeapAlign);
  for (size_t startOff : {size_t{0}, size_t{HeapAlign}, kCard - HeapAlign}) {
    for (size_t numCards :
         {1u, 2u, 3u, 4u, 5u, 8u, 9u, 16u, 17u, 1000u, 1024u, 1025u}) {
      if (numCards > maxCards)
        continue;
      for (size_t tail : {size_t{0}, size_t{HeapAlign}}) {
        const char *start = base + startOff;
        checkRange(start, start + numCards * kCard + tail);
      }
    }
  }
  // To the end of the segment: the last index is one past the table.
  checkRange(segment.start(), segment.hiLim());
  checkRange(base + HeapAlign, segment.hiLim());
}

} // namespace

#endif // HERMESVM_GCVALUE_MALLOC
