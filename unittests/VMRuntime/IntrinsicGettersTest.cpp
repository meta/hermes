/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/IntrinsicGetters-inline.h"

#include "hermes/BCGen/HBC/BCProviderFromSrc.h"
#include "hermes/VM/HiddenClass.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/Runtime.h"

#include "VMRuntimeTestHelpers.h"

#include "gtest/gtest.h"

using namespace hermes;
using namespace hermes::vm;

namespace {

using G = IntrinsicGetterGroup;

/// Each test gets a fresh runtime, so one mutation cannot leak into the
/// next case.
class IntrinsicGettersTest : public RuntimeTestFixture {
 protected:
  /// Run \p code as a script and expect it to complete normally.
  void run(const char *code) {
    hbc::CompileFlags flags;
    EXPECT_EQ(
        runtime.run(code, "source/url", flags), ExecutionStatus::RETURNED);
  }

  /// \return whether group \p g is valid now.
  bool valid(G g) {
    return intrinsicGetterGroupValid(runtime, g);
  }

  /// Expect every group to be valid except \p invalid.
  void expectOnlyInvalid(G invalid) {
    for (unsigned i = 0; i != (unsigned)G::_count; ++i)
      EXPECT_EQ(valid((G)i), (G)i != invalid) << "group " << i;
  }

  /// \return the number of revalidations so far.
  uint64_t revalidations() const {
    return runtime.intrinsicGetterRevalidations_;
  }

  /// \return true if the prototype in \p proto is in dictionary mode.
  bool isDictionary(const PinnedValue<JSObject> &proto) {
    return vmcast<JSObject>(proto.getHermesValue())
        ->getClass(runtime)
        ->isDictionary();
  }
};

/// Put the object that \p expr evaluates to in dictionary mode by adding
/// and then deleting 100 properties.
std::string dictionaryCode(const char *expr) {
  return std::string("(function(o){ for (var i = 0; i < 100; ++i) ") +
      "o['p' + i] = i; for (var i = 0; i < 100; ++i) delete o['p' + i]; })(" +
      expr + ");";
}

TEST_F(IntrinsicGettersTest, FreshRuntimeAllValid) {
  for (unsigned i = 0; i != (unsigned)G::_count; ++i)
    EXPECT_TRUE(valid((G)i)) << "group " << i;
}

// An own `length` on a per-kind prototype shadows the intrinsic getter;
// deleting it restores validity (recovery).
TEST_F(IntrinsicGettersTest, PerKindShadowAndRecovery) {
  EXPECT_TRUE(valid(G::TypedArray));
  run("Object.defineProperty(Uint8Array.prototype, 'length', "
      "{get(){return 7}, configurable: true});");
  expectOnlyInvalid(G::TypedArray);
  run("delete Uint8Array.prototype.length;");
  EXPECT_TRUE(valid(G::TypedArray));
}

// Redefining the accessor in place with the same flags does not change
// the class; only the bump in updateOwnProperty moves the epoch. Fails
// without the bump.
TEST_F(IntrinsicGettersTest, InPlaceRedefinitionBumpsEpoch) {
  EXPECT_TRUE(valid(G::TypedArray));
  uint64_t before = runtime.getFullParentCacheEpoch();
  run("Object.defineProperty(Object.getPrototypeOf(Uint8Array.prototype), "
      "'length', {get(){return 42}});");
  EXPECT_GT(runtime.getFullParentCacheEpoch(), before);
  EXPECT_FALSE(valid(G::TypedArray));
}

// Changing a per-kind prototype's parent bumps the epoch only if that
// prototype is marked. Fails if Int16Array.prototype is not marked.
TEST_F(IntrinsicGettersTest, PerKindSetPrototypeOf) {
  EXPECT_TRUE(valid(G::TypedArray));
  run("Object.setPrototypeOf(Int16Array.prototype, {});");
  EXPECT_FALSE(valid(G::TypedArray));
}

// Map's size getter is an intrinsic getter, but not Set's. Fails if any
// intrinsic getter is accepted.
TEST_F(IntrinsicGettersTest, WrongIntrinsicGetter) {
  EXPECT_TRUE(valid(G::Set));
  run("Object.defineProperty(Set.prototype, 'size', "
      "Object.getOwnPropertyDescriptor(Map.prototype, 'size'));");
  expectOnlyInvalid(G::Set);
}

// %TypedArray%.prototype's byteLength getter installed as its `length`:
// a getter of the same group under another name. Fails if any getter of
// the group is accepted.
TEST_F(IntrinsicGettersTest, WrongIntrinsicGetterSameGroup) {
  EXPECT_TRUE(valid(G::TypedArray));
  run("var TAProto = Object.getPrototypeOf(Uint8Array.prototype);"
      "Object.defineProperty(TAProto, 'length', "
      "Object.getOwnPropertyDescriptor(TAProto, 'byteLength'));");
  expectOnlyInvalid(G::TypedArray);
}

// (a) A dictionary holder: in-place replacement of the getter.
TEST_F(IntrinsicGettersTest, DictReplaceInPlace) {
  run(dictionaryCode("Map.prototype").c_str());
  ASSERT_TRUE(isDictionary(runtime.mapPrototype));
  EXPECT_TRUE(valid(G::Map));
  run("Object.defineProperty(Map.prototype, 'size', {get(){return 5}});");
  EXPECT_FALSE(valid(G::Map));
}

// (b) A dictionary holder: deleting the getter keeps the class.
TEST_F(IntrinsicGettersTest, DictDelete) {
  run(dictionaryCode("Map.prototype").c_str());
  ASSERT_TRUE(isDictionary(runtime.mapPrototype));
  EXPECT_TRUE(valid(G::Map));
  run("delete Map.prototype.size;");
  EXPECT_FALSE(valid(G::Map));
}

// (c) A dictionary holder: a flag update that keeps the getter moves the
// epoch, causes one revalidation, and the group is valid again.
TEST_F(IntrinsicGettersTest, DictFlagUpdateStaysValid) {
  run(dictionaryCode("Map.prototype").c_str());
  ASSERT_TRUE(isDictionary(runtime.mapPrototype));
  EXPECT_TRUE(valid(G::Map));
  uint64_t before = runtime.getFullParentCacheEpoch();
  uint64_t revs = revalidations();
  run("Object.defineProperty(Map.prototype, 'size', {enumerable: true});");
  EXPECT_GT(runtime.getFullParentCacheEpoch(), before);
  EXPECT_TRUE(valid(G::Map));
  EXPECT_EQ(revalidations(), revs + 1);
}

// (d) A dictionary per-kind prototype gains an own `length`.
TEST_F(IntrinsicGettersTest, DictPerKindAddOwn) {
  run(dictionaryCode("Int8Array.prototype").c_str());
  ASSERT_TRUE(isDictionary(runtime.Int8ArrayPrototype));
  EXPECT_TRUE(valid(G::TypedArray));
  run("Object.defineProperty(Int8Array.prototype, 'length', {value: 3});");
  EXPECT_FALSE(valid(G::TypedArray));
}

// (e) A dictionary per-kind prototype changes its parent, which keeps the
// class.
TEST_F(IntrinsicGettersTest, DictPerKindSetPrototypeOf) {
  run(dictionaryCode("Int8Array.prototype").c_str());
  ASSERT_TRUE(isDictionary(runtime.Int8ArrayPrototype));
  EXPECT_TRUE(valid(G::TypedArray));
  run("Object.setPrototypeOf(Int8Array.prototype, Object.prototype);");
  EXPECT_FALSE(valid(G::TypedArray));
}

// An invalid group is revalidated once per epoch, not on every call.
// Fails if the checked-epoch shortcut is missing.
TEST_F(IntrinsicGettersTest, CheckedEpochSkipsRevalidation) {
  run("Object.defineProperty(Uint8Array.prototype, 'length', "
      "{get(){return 7}, configurable: true});");
  EXPECT_FALSE(valid(G::TypedArray));
  uint64_t revs = revalidations();
  EXPECT_FALSE(valid(G::TypedArray));
  EXPECT_FALSE(valid(G::TypedArray));
  EXPECT_EQ(revalidations(), revs);
  runtime.incParentCacheEpoch();
  EXPECT_FALSE(valid(G::TypedArray));
  EXPECT_EQ(revalidations(), revs + 1);
  EXPECT_FALSE(valid(G::TypedArray));
  EXPECT_EQ(revalidations(), revs + 1);
}

// tryGetIntrinsicGetter reports what served a read, the group and the
// receiver's cell kind (the JIT tier records them), and declines the names
// of other groups.
TEST_F(IntrinsicGettersTest, TryGetReportsGroupAndKind) {
  struct : public Locals {
    PinnedValue<JSObject> ta;
    PinnedValue<JSObject> map;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  hbc::CompileFlags flags;
  CallResult<HermesValue> res =
      runtime.run("new Int16Array(3)", "source/url", flags);
  ASSERT_NE(res, ExecutionStatus::EXCEPTION);
  lv.ta.castAndSetHermesValue<JSObject>(*res);
  res = runtime.run("var m = new Map(); m.set(1, 2); m", "source/url", flags);
  ASSERT_NE(res, ExecutionStatus::EXCEPTION);
  lv.map.castAndSetHermesValue<JSObject>(*res);

  auto symId = [](Predefined::Str s) { return Predefined::getSymbolID(s); };
  IntrinsicGetterHit hit{G::Set, CellKind::JSObjectKind};
  OptValue<HermesValue> taLen = tryGetIntrinsicGetter(
      runtime, *lv.ta, symId(Predefined::byteLength), &hit);
  ASSERT_TRUE(taLen.hasValue());
  EXPECT_EQ(taLen.getValue().getNumber(), 6);
  EXPECT_TRUE(hit.group == G::TypedArray);
  EXPECT_TRUE(hit.kind == CellKind::Int16ArrayKind);

  OptValue<HermesValue> mapSize =
      tryGetIntrinsicGetter(runtime, *lv.map, symId(Predefined::size), &hit);
  ASSERT_TRUE(mapSize.hasValue());
  EXPECT_EQ(mapSize.getValue().getNumber(), 1);
  EXPECT_TRUE(hit.group == G::Map);
  EXPECT_TRUE(hit.kind == CellKind::JSMapKind);

  EXPECT_FALSE(tryGetIntrinsicGetter(runtime, *lv.ta, symId(Predefined::size))
                   .hasValue());
  EXPECT_FALSE(
      tryGetIntrinsicGetter(runtime, *lv.map, symId(Predefined::length))
          .hasValue());
}

} // namespace
