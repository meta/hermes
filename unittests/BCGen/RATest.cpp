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

/// \return an interval whose segments are \p segs, appended in the given order
/// without merging.
Interval makeInterval(std::initializer_list<std::pair<size_t, size_t>> segs) {
  Interval ivl;
  for (auto [start, end] : segs)
    ivl.segments_.push_back(Segment(start, end));
  return ivl;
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

  // An empty segment inside another segment intersects it. The first segment
  // of `b` ends where the empty segment of `a` does, and the second one
  // contains it.
  Interval a = makeInterval({{4, 4}, {6, 7}});
  Interval b = makeInterval({{0, 4}, {3, 5}});
  EXPECT_TRUE(a.intersects(b));
  EXPECT_TRUE(b.intersects(a));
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
