/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JIT/Config.h"

#if HERMESVM_JIT

#include "../../lib/VM/JIT/JitHandlers.h"

#include "VMRuntimeTestHelpers.h"

#include "hermes/VM/IntrinsicGetters.h"
#include "hermes/VM/Predefined.h"

#include "gtest/gtest.h"

using namespace hermes::vm;

namespace {

/// The taSeen value of typed-array kind \p kind: its kind index + 1.
uint8_t taVal(CellKind kind) {
  return (uint8_t)((unsigned)kind -
                   (unsigned)CellKind::TypedArrayBaseKind_first + 1);
}

/// A TypedArray group hit on a receiver of kind \p kind.
IntrinsicGetterHit taHit(CellKind kind) {
  return IntrinsicGetterHit{IntrinsicGetterGroup::TypedArray, kind};
}

// The typed-array observation moves 0 -> A -> 255 and stays there;
// `seen` is set by the first call, and `changed` marks each transition but
// not a repeat. Fails if a repeat of A, or of any kind at 255, sets
// `changed`, if a second kind replaces A instead of giving 255, or if a
// kind at 255 leaves it.
TEST(JitIntrinsicPrepTest, TypedArrayTransitions) {
  const uint8_t a = taVal(CellKind::Uint8ArrayKind);
  const uint8_t b = taVal(CellKind::Float64ArrayKind);
  ASSERT_EQ(1u, a);
  ASSERT_NE(a, b);
  JitByIdSiteRecord site;
  EXPECT_EQ(0u, site.taSeen);

  recordByIdIntrinsic(site, taHit(CellKind::Uint8ArrayKind));
  EXPECT_EQ(1u, site.seen);
  EXPECT_EQ(1u, site.changed);
  EXPECT_EQ(a, site.taSeen);

  site.changed = 0;
  recordByIdIntrinsic(site, taHit(CellKind::Uint8ArrayKind));
  EXPECT_EQ(0u, site.changed);
  EXPECT_EQ(a, site.taSeen);

  recordByIdIntrinsic(site, taHit(CellKind::Float64ArrayKind));
  EXPECT_EQ(1u, site.changed);
  EXPECT_EQ(JitByIdSiteRecord::kTASeveral, site.taSeen);

  site.changed = 0;
  recordByIdIntrinsic(site, taHit(CellKind::Uint8ArrayKind));
  recordByIdIntrinsic(site, taHit(CellKind::Float64ArrayKind));
  recordByIdIntrinsic(site, taHit(CellKind::BigInt64ArrayKind));
  EXPECT_EQ(0u, site.changed);
  EXPECT_EQ(JitByIdSiteRecord::kTASeveral, site.taSeen);
}

// The last kind of the range gets 12, the number of kinds.
TEST(JitIntrinsicPrepTest, LastKind) {
  JitByIdSiteRecord site;
  recordByIdIntrinsic(site, taHit(CellKind::TypedArrayBaseKind_last));
  EXPECT_EQ(12u, site.taSeen);
}

// Another group sets `seen` and `changed` on the site's first call, as
// recordByIdObservation does, and leaves taSeen alone. Fails if a repeat
// sets `changed`, or if a Map hit is taken for a typed array.
TEST(JitIntrinsicPrepTest, OtherGroup) {
  JitByIdSiteRecord site;
  recordByIdIntrinsic(
      site, IntrinsicGetterHit{IntrinsicGetterGroup::Map, CellKind::JSMapKind});
  EXPECT_EQ(1u, site.seen);
  EXPECT_EQ(1u, site.changed);
  EXPECT_EQ(0u, site.taSeen);
  site.changed = 0;
  recordByIdIntrinsic(
      site, IntrinsicGetterHit{IntrinsicGetterGroup::Map, CellKind::JSMapKind});
  EXPECT_EQ(1u, site.seen);
  EXPECT_EQ(0u, site.changed);
  EXPECT_EQ(0u, site.taSeen);
}

// Progress: a single observed kind that the body neither emitted nor
// failed to prepare. Fails if any of the three conditions is dropped.
TEST(JitIntrinsicPrepTest, CanProgress) {
  const uint8_t a = taVal(CellKind::Int16ArrayKind);
  JitByIdSiteRecord site;
  EXPECT_FALSE(byIdIntrinsicCanProgress(site));
  site.taSeen = a;
  EXPECT_TRUE(byIdIntrinsicCanProgress(site));
  site.taTier = a;
  EXPECT_FALSE(byIdIntrinsicCanProgress(site));
  site.taTier = 0;
  site.taFailed = a;
  EXPECT_FALSE(byIdIntrinsicCanProgress(site));
  site.taFailed = 0;
  site.taSeen = JitByIdSiteRecord::kTASeveral;
  EXPECT_FALSE(byIdIntrinsicCanProgress(site));
  // At 255 with a tier for one kind: still no progress.
  site.taTier = a;
  EXPECT_FALSE(byIdIntrinsicCanProgress(site));
}

// The carry-forward keeps the observed typed-array state and the previous
// body's preparation (the 255 rule reads taTier), and resets the string
// tier's emitted state. Fails if it resets taTier.
TEST(JitIntrinsicPrepTest, CarryForward) {
  JitByIdSiteRecord site;
  site.changed = 1;
  site.unchangedCrossings = 2;
  site.chainEmitted = 1;
  site.chainEntryEmitted = 1;
  site.sawString = 1;
  site.stringTier = JitByIdStringTier::Method;
  site.stringProtoId = 9;
  site.stringProtoCount = 7;
  site.taSeen = JitByIdSiteRecord::kTASeveral;
  site.taTier = 3;
  site.taClassId = 1234;
  site.taFailed = 5;
  carryForwardByIdSite(site);
  EXPECT_EQ(JitByIdSiteRecord::kTASeveral, site.taSeen);
  EXPECT_EQ(3u, site.taTier);
  EXPECT_EQ(1234u, site.taClassId);
  EXPECT_EQ(5u, site.taFailed);
  EXPECT_EQ(1u, site.sawString);
  EXPECT_EQ(JitByIdStringTier::NotPrepared, site.stringTier);
  EXPECT_EQ(0u, site.stringProtoId);
  EXPECT_EQ(0u, site.stringProtoCount);
  EXPECT_EQ(0u, site.changed);
  EXPECT_EQ(0u, site.unchangedCrossings);
  EXPECT_EQ(0u, site.chainEmitted);
  EXPECT_EQ(0u, site.chainEntryEmitted);
}

using JitIntrinsicPrepRuntimeTest = RuntimeTestFixture;

/// The symbol of predefined string \p s.
SymbolID sym(Predefined::Str s) {
  return Predefined::getSymbolID(s);
}

// Preparation selects taSeen if it is a single kind, else at 255 the
// previous taTier, and asks for the lazy ID of that kind's root class;
// a 0 ID marks the kind failed. Fails if the 255 rule ignores the
// previous tier, if the wrong root class is asked for, if a 0 ID yields
// a tier, or if a stale taFailed or taClassId survives.
TEST_F(JitIntrinsicPrepRuntimeTest, Prepare) {
  const uint8_t u16 = taVal(CellKind::Uint16ArrayKind);
  HiddenClass *asked = nullptr;
  uint16_t answer = 0;
  auto lazyId = [&](HiddenClass *hc) {
    asked = hc;
    return answer;
  };

  // A single kind with an ID: the tier.
  JitByIdSiteRecord site;
  site.taSeen = u16;
  site.taFailed = 9;
  answer = 77;
  prepareByIdIntrinsic(runtime, site, sym(Predefined::byteLength), lazyId);
  EXPECT_EQ(*runtime.classUint16Array, asked);
  EXPECT_EQ(u16, site.taTier);
  EXPECT_EQ(77u, site.taClassId);
  EXPECT_EQ(0u, site.taFailed);

  // At 255 the previous tier's kind is prepared again.
  site.taSeen = JitByIdSiteRecord::kTASeveral;
  asked = nullptr;
  answer = 78;
  prepareByIdIntrinsic(runtime, site, sym(Predefined::length), lazyId);
  EXPECT_EQ(*runtime.classUint16Array, asked);
  EXPECT_EQ(u16, site.taTier);
  EXPECT_EQ(78u, site.taClassId);

  // No ID: no tier, the kind failed.
  site.taSeen = u16;
  answer = 0;
  prepareByIdIntrinsic(runtime, site, sym(Predefined::byteOffset), lazyId);
  EXPECT_EQ(0u, site.taTier);
  EXPECT_EQ(0u, site.taClassId);
  EXPECT_EQ(u16, site.taFailed);

  // At 255 with no previous tier: nothing, and no lazy ID requested.
  site.taSeen = JitByIdSiteRecord::kTASeveral;
  asked = nullptr;
  answer = 79;
  prepareByIdIntrinsic(runtime, site, sym(Predefined::length), lazyId);
  EXPECT_EQ(nullptr, asked);
  EXPECT_EQ(0u, site.taTier);
  EXPECT_EQ(0u, site.taClassId);
  EXPECT_EQ(0u, site.taFailed);

  // Another name: nothing.
  site.taSeen = u16;
  site.taTier = u16;
  site.taClassId = 5;
  site.taFailed = 3;
  prepareByIdIntrinsic(runtime, site, sym(Predefined::size), lazyId);
  EXPECT_EQ(nullptr, asked);
  EXPECT_EQ(0u, site.taTier);
  EXPECT_EQ(0u, site.taClassId);
  EXPECT_EQ(0u, site.taFailed);
}

// The element widths the byteLength shift uses. Fails if a kind maps to
// another's width.
TEST(JitIntrinsicPrepTest, LogWidth) {
  const std::pair<CellKind, unsigned> widths[] = {
      {CellKind::Uint8ArrayKind, 0},
      {CellKind::Int8ArrayKind, 0},
      {CellKind::Uint8ClampedArrayKind, 0},
      {CellKind::Uint16ArrayKind, 1},
      {CellKind::Int16ArrayKind, 1},
      {CellKind::Uint32ArrayKind, 2},
      {CellKind::Int32ArrayKind, 2},
      {CellKind::Float16ArrayKind, 1},
      {CellKind::Float32ArrayKind, 2},
      {CellKind::Float64ArrayKind, 3},
      {CellKind::BigUint64ArrayKind, 3},
      {CellKind::BigInt64ArrayKind, 3},
  };
  static_assert(
      sizeof(widths) / sizeof(widths[0]) ==
          (unsigned)CellKind::TypedArrayBaseKind_last -
              (unsigned)CellKind::TypedArrayBaseKind_first + 1,
      "every typed-array kind is listed");
  for (const auto &w : widths)
    EXPECT_EQ(w.second, typedArrayTierLogWidth(taVal(w.first)))
        << "kind " << (unsigned)w.first;
}

} // namespace

#endif // HERMESVM_JIT
