/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "llvh/Support/Casting.h"
#include "llvh/Support/SourceMgr.h"
#include "llvh/Support/YAMLParser.h"

#include "hermes/AST/Context.h"
#include "hermes/BCGen/RegAlloc.h"

#include "gtest/gtest.h"

using namespace hermes;

namespace {

/// \return an interval with the segments \p segs, added in the given order.
Interval makeInterval(std::initializer_list<std::pair<size_t, size_t>> segs) {
  Interval ivl;
  for (auto [start, end] : segs)
    ivl.add(Segment(start, end));
  return ivl;
}

/// \return the segments of \p ivl as pairs of start and end.
std::vector<std::pair<size_t, size_t>> segmentsOf(const Interval &ivl) {
  std::vector<std::pair<size_t, size_t>> res;
  for (Segment s : ivl.segments())
    res.emplace_back(s.start_, s.end_);
  return res;
}

using Segments = std::vector<std::pair<size_t, size_t>>;

TEST(RegisterAllocatorTest, IntervalAddSegmentTest) {
  // Kept in order, and separate if there is a gap.
  Interval ivl = makeInterval({{10, 12}, {0, 2}, {20, 22}});
  EXPECT_EQ((Segments{{0, 2}, {10, 12}, {20, 22}}), segmentsOf(ivl));
  EXPECT_EQ(0u, ivl.start());
  EXPECT_EQ(22u, ivl.end());
  EXPECT_EQ(22u, ivl.size());

  // Extends its neighbor when it touches or overlaps it.
  ivl.add(Segment(2, 4));
  ivl.add(Segment(8, 11));
  EXPECT_EQ((Segments{{0, 4}, {8, 12}, {20, 22}}), segmentsOf(ivl));

  // Joins everything that it covers or touches.
  ivl.add(Segment(4, 20));
  EXPECT_EQ((Segments{{0, 22}}), segmentsOf(ivl));

  // Only the last segment matters for one that does not start before it: a gap,
  // the same start, touching, inside, and overlapping.
  ivl.add(Segment(30, 32));
  EXPECT_EQ((Segments{{0, 22}, {30, 32}}), segmentsOf(ivl));
  ivl.add(Segment(30, 33));
  ivl.add(Segment(33, 36));
  ivl.add(Segment(31, 32));
  ivl.add(Segment(35, 40));
  EXPECT_EQ((Segments{{0, 22}, {30, 40}}), segmentsOf(ivl));

  // One that starts before the last segment can join more, also if it ends
  // after it.
  ivl.add(Segment(20, 50));
  EXPECT_EQ((Segments{{0, 50}}), segmentsOf(ivl));
}

TEST(RegisterAllocatorTest, IntervalAddIntervalTest) {
  Interval a = makeInterval({{0, 2}, {10, 12}, {20, 22}});
  a.add(makeInterval({{2, 3}, {5, 6}, {11, 21}, {30, 31}}));
  EXPECT_EQ((Segments{{0, 3}, {5, 6}, {10, 22}, {30, 31}}), segmentsOf(a));

  // An interval that covers several segments.
  Interval b = makeInterval({{40, 41}, {50, 51}});
  b.add(makeInterval({{0, 1}, {39, 60}}));
  EXPECT_EQ((Segments{{0, 1}, {39, 60}}), segmentsOf(b));

  // Empty intervals.
  Interval c;
  EXPECT_EQ(0u, c.size());
  c.add(Interval());
  EXPECT_EQ(Segments{}, segmentsOf(c));
  c.add(a);
  EXPECT_EQ(segmentsOf(a), segmentsOf(c));
  c.add(Interval());
  EXPECT_EQ(segmentsOf(a), segmentsOf(c));
}

TEST(RegisterAllocatorTest, IntervalIntersectsTest) {
  // Overlapping hulls whose segments only fall into each other's holes.
  Interval holes1 = makeInterval({{10, 12}, {0, 2}, {20, 22}});
  Interval holes2 = makeInterval({{14, 16}, {3, 5}});
  EXPECT_FALSE(holes1.intersects(holes2));
  EXPECT_FALSE(holes2.intersects(holes1));

  Interval overlap = makeInterval({{30, 40}, {15, 21}});
  EXPECT_TRUE(holes1.intersects(overlap));
  EXPECT_TRUE(overlap.intersects(holes1));

  // Touching is not intersecting.
  Interval touching = makeInterval({{2, 10}, {12, 14}});
  EXPECT_FALSE(holes1.intersects(touching));
  EXPECT_FALSE(touching.intersects(holes1));

  // An empty segment inside another segment intersects it.
  Interval a = makeInterval({{4, 4}, {6, 7}});
  Interval b = makeInterval({{0, 2}, {3, 5}});
  EXPECT_TRUE(a.intersects(b));
  EXPECT_TRUE(b.intersects(a));

  EXPECT_FALSE(a.intersects(Interval()));
  EXPECT_FALSE(Interval().intersects(a));
}

TEST(RegisterAllocatorTest, RegisterFileTest) {
  RegisterFile File;

  // We are starting with an empty register file.
  EXPECT_EQ(File.getNumLiveRegisters(RegClass::Other), 0u);
  EXPECT_EQ(File.getMaxRegisterUsage(RegClass::Other), 0u);

  // Allocate a few registers.
  Register R1 = File.allocateRegister(RegClass::Other);
  Register R2 = File.allocateRegister(RegClass::Other);
  Register R3 = File.allocateRegister(RegClass::Other);
  // Make sure we know which registers are alive.
  EXPECT_EQ(File.getMaxRegisterUsage(RegClass::Other), 3u);
  EXPECT_TRUE(File.isUsed(R1));
  EXPECT_TRUE(File.isUsed(R2));
  EXPECT_TRUE(File.isUsed(R3));

  EXPECT_FALSE(File.isFree(R1));
  EXPECT_FALSE(File.isFree(R2));
  EXPECT_FALSE(File.isFree(R3));

  EXPECT_EQ(File.getMaxRegisterUsage(RegClass::Other), 3u);

  // Make sure we can kill registers and things keep working.
  File.killRegister(R2);
  EXPECT_TRUE(File.isUsed(R1));
  EXPECT_FALSE(File.isUsed(R2));
  EXPECT_TRUE(File.isUsed(R3));

  EXPECT_TRUE(File.isFree(R2));

  // Make sure we can reuse the freed register.
  Register R4 = File.allocateRegister(RegClass::Other);
  EXPECT_EQ(File.getMaxRegisterUsage(RegClass::Other), 3u);

  File.killRegister(R1);
  File.killRegister(R3);
  File.killRegister(R4);

  // Make sure that all registers have been freed.
  EXPECT_EQ(File.getNumLiveRegisters(RegClass::Other), 0u);

  // Make sure we can allocate lots of registers and free them in some order.
  std::vector<Register> regs;
  for (int i = 0; i < 1000; i++) {
    regs.push_back(File.allocateRegister(RegClass::Other));
  }
  for (auto &R : regs) {
    File.killRegister(R);
  }
  // Make sure that all registers have been freed again.
  EXPECT_EQ(File.getNumLiveRegisters(RegClass::Other), 0u);
}

} // end anonymous namespace
