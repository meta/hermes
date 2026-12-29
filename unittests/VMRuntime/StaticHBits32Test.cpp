/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

/// \file
/// Tests of the functions that native code calls for raw integers.

#include "VMRuntimeTestHelpers.h"

#include "hermes/Support/Conversions.h"
#include "hermes/VM/FastArray.h"
#include "hermes/VM/StaticHUtils.h"
#include "hermes/VM/static_h.h"

#include "gtest/gtest.h"

#include <cmath>
#include <cstdint>
#include <limits>

using namespace hermes;
using namespace hermes::vm;

namespace {

/// Every number is converted as by ToInt32, in the range of a fast conversion
/// or not.
TEST(StaticHBits32ConversionTest, ToBits) {
  const double two31 = 2147483648.0;
  const double two53 = 9007199254740992.0;
  const double two63 = two31 * 2 * two31;
  const double magnitudes[] = {
      0,
      0.5,
      1,
      1.9,
      two31 - 1,
      two31,
      two31 + 1,
      two31 + 1.5,
      two31 * 2 - 1,
      two31 * 2,
      two31 * 2 + 1,
      two31 * 3,
      two53 - 1,
      two53,
      two53 + 2,
      two63 - 1024,
      two63,
      two63 + 2048,
      two63 * 2,
      1e300,
      5e-324,
      HUGE_VAL};
  for (double magnitude : magnitudes) {
    for (double d : {magnitude, -magnitude})
      EXPECT_EQ(_sh_to_bits_double(d), truncateToUInt32(d)) << d;
  }
  EXPECT_EQ(_sh_to_bits_double(std::numeric_limits<double>::quiet_NaN()), 0u);
  // Some results that do not depend on another implementation.
  EXPECT_EQ(_sh_to_bits_double(-1), 0xffffffffu);
  EXPECT_EQ(_sh_to_bits_double(two31 * 2 - 1), 0xffffffffu);
  EXPECT_EQ(_sh_to_bits_double(-two31), 0x80000000u);
  EXPECT_EQ(_sh_to_bits_double(two31), 0x80000000u);
  EXPECT_EQ(_sh_to_bits_double(two31 * 6 + 5), 5u);
  EXPECT_EQ(_sh_to_bits_double(-1.9), 0xffffffffu);
}

/// Integers in the range of the type are converted exactly.
TEST(StaticHBits32ConversionTest, IntegersToBits) {
  for (int32_t i :
       {0,
        1,
        -1,
        123456789,
        std::numeric_limits<int32_t>::min(),
        std::numeric_limits<int32_t>::max()})
    EXPECT_EQ(_sh_int32_to_bits(i), static_cast<uint32_t>(i)) << i;
  for (uint32_t u : {0u, 1u, 0x7fffffffu, 0x80000000u, 0xffffffffu})
    EXPECT_EQ(_sh_uint32_to_bits(u), u) << u;
}

/// A variable without a value is converted to some integer. No assert fails.
TEST(StaticHBits32ConversionTest, UndefinedToBits) {
  const double undefined = _sh_ljs_get_double(_sh_ljs_undefined());
  (void)_sh_int32_to_bits(undefined);
  (void)_sh_uint32_to_bits(undefined);
}

#ifndef NDEBUG
/// In builds with asserts, every other number is an error.
TEST(StaticHBits32ConversionTest, NotAnInteger) {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  for (double d : {0.5, -0.0, 2147483648.0, -2147483649.0, nan, 1e300}) {
    EXPECT_DEATH_IF_SUPPORTED(
        { (void)_sh_int32_to_bits(d); }, "the number is not an int32")
        << d;
  }
  for (double d : {0.5, -0.0, -1.0, 4294967296.0, nan, 1e300}) {
    EXPECT_DEATH_IF_SUPPORTED(
        { (void)_sh_uint32_to_bits(d); }, "the number is not a uint32")
        << d;
  }
}
#endif

using StaticHBits32Test = RuntimeTestFixture;

/// \return whether \p access, which calls a function for native code, throws.
template <typename Fn>
bool throws(Runtime &runtime, const Fn &access) {
  SHRuntime *shr = getSHRuntime(runtime);
  SHLocals *const locals = runtime.shLocals;
  PinnedHermesValue *const frame = runtime.getCurrentFrame().ptr();
  const uint32_t stackSize = runtime.getStackPointer() - frame;
  SHJmpBuf jmpBuf;
  if (_sh_try(shr, &jmpBuf) == 0) {
    access();
    _sh_end_try(shr, &jmpBuf);
    return false;
  }
  _sh_catch(shr, locals, frame, stackSize);
  return true;
}

/// The index of an element is an unsigned integer less than the length.
TEST_F(StaticHBits32Test, FastArray) {
  struct : public Locals {
    PinnedValue<> arr;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto arrRes = FastArray::create(runtime);
  ASSERT_NE(arrRes, ExecutionStatus::EXCEPTION);
  lv.arr = *arrRes;
  const uint32_t length = 3;
  for (uint32_t i = 0; i < length; ++i) {
    lv.value = HermesValue::encodeUntrustedNumberValue(i + 0.5);
    ASSERT_NE(
        FastArray::push(Handle<FastArray>::vmcast(&lv.arr), runtime, lv.value),
        ExecutionStatus::EXCEPTION);
  }

  SHRuntime *shr = getSHRuntime(runtime);
  SHLegacyValue *arr = lv.arr.getPinnedHermesValue();
  auto load = [shr, arr](uint32_t index) {
    return _sh_ljs_get_double(_sh_fastarray_load_u32(shr, arr, index));
  };
  for (uint32_t i = 0; i < length; ++i)
    EXPECT_EQ(load(i), i + 0.5);
  lv.value = HermesValue::encodeUntrustedNumberValue(-1.5);
  _sh_fastarray_store_u32(
      shr, lv.value.getPinnedHermesValue(), arr, length - 1);
  EXPECT_EQ(load(length - 1), -1.5);
  EXPECT_EQ(load(length - 2), length - 2 + 0.5);

  // The last one is -1.
  for (uint32_t index : {length, 0x80000000u, 0xffffffffu}) {
    EXPECT_TRUE(throws(runtime, [&load, index]() { load(index); })) << index;
    EXPECT_TRUE(throws(runtime, [shr, arr, index]() {
      _sh_fastarray_store_u32(shr, arr, arr, index);
    })) << index;
  }
  EXPECT_FALSE(throws(runtime, [&load]() { load(0); }));
}

} // namespace
