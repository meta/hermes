/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/Operations.h"

#include "VMRuntimeTestHelpers.h"

#include "gtest/gtest.h"

#include <vector>

using namespace hermes::vm;

namespace {

using InlineEqualityTest = RuntimeTestFixture;

/// Check strictEqualityTestInline against strictEqualityTest for every
/// ordered pair of \p values, and toBooleanInline against toBoolean for every
/// value.
void checkAgainstOutOfLine(const std::vector<HermesValue> &values) {
  for (size_t i = 0; i < values.size(); ++i) {
    HermesValue x = values[i];
    EXPECT_EQ(toBoolean(x), toBooleanInline(x))
        << "toBoolean of value " << i << " raw 0x" << std::hex << x.getRaw();
    for (size_t j = 0; j < values.size(); ++j) {
      HermesValue y = values[j];
      EXPECT_EQ(strictEqualityTest(x, y), strictEqualityTestInline(x, y))
          << "values " << i << ", " << j << " raw 0x" << std::hex << x.getRaw()
          << ", 0x" << y.getRaw();
    }
  }
}

/// Raw HermesValues that JS cannot put in a register: NaNs of both signs and
/// several payloads, next to the values they could be confused with.
TEST_F(InlineEqualityTest, RawNumbersAndTags) {
  std::vector<HermesValue> values = {
      // Positive canonical NaN.
      HermesValue::fromRaw(0x7ff8000000000000ull),
      // Negative canonical NaN.
      HermesValue::fromRaw(0xfff8000000000000ull),
      // Positive NaNs with other payloads.
      HermesValue::fromRaw(0x7ff8000000000001ull),
      HermesValue::fromRaw(0x7fffffffffffffffull),
      HermesValue::encodeTrustedNumberValue(+0.0),
      HermesValue::encodeTrustedNumberValue(-0.0),
      HermesValue::encodeTrustedNumberValue(1),
      HermesValue::encodeBoolValue(true),
      HermesValue::encodeBoolValue(false),
      HermesValue::encodeUndefinedValue(),
      HermesValue::encodeNullValue(),
  };
  for (HermesValue v : values)
    if (v.isDouble() && std::isnan(v.getDouble()))
      EXPECT_FALSE(strictEqualityTestInline(v, v));
  EXPECT_TRUE(strictEqualityTestInline(values[4], values[5]));
  EXPECT_FALSE(toBooleanInline(values[5]));
  checkAgainstOutOfLine(values);
}

/// Strings and BigInts with equal contents in different cells, a symbol, and
/// the raw values of the previous test.
TEST_F(InlineEqualityTest, CellsAndSymbol) {
  struct : public Locals {
    PinnedValue<StringPrimitive> s1;
    PinnedValue<StringPrimitive> s2;
    PinnedValue<StringPrimitive> s3;
    PinnedValue<StringPrimitive> sEmpty;
    PinnedValue<BigIntPrimitive> b1;
    PinnedValue<BigIntPrimitive> b2;
    PinnedValue<BigIntPrimitive> b3;
    PinnedValue<BigIntPrimitive> b0;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  createNoThrowForTest(runtime, createUTF16Ref(u"hello"), lv.s1);
  createNoThrowForTest(runtime, createUTF16Ref(u"hello"), lv.s2);
  createNoThrowForTest(runtime, createUTF16Ref(u"hi"), lv.s3);
  createNoThrowForTest(runtime, createUTF16Ref(u""), lv.sEmpty);
  fromSignedNoThrowForTest(runtime, 1, lv.b1);
  fromSignedNoThrowForTest(runtime, 1, lv.b2);
  fromSignedNoThrowForTest(runtime, -22, lv.b3);
  fromSignedNoThrowForTest(runtime, 0, lv.b0);

  // No allocation from here on: the values below are not rooted themselves.
  std::vector<HermesValue> values = {
      HermesValue::encodeStringValue(lv.s1.get()),
      HermesValue::encodeStringValue(lv.s2.get()),
      HermesValue::encodeStringValue(lv.s3.get()),
      HermesValue::encodeStringValue(lv.sEmpty.get()),
      HermesValue::encodeBigIntValue(lv.b1.get()),
      HermesValue::encodeBigIntValue(lv.b2.get()),
      HermesValue::encodeBigIntValue(lv.b3.get()),
      HermesValue::encodeBigIntValue(lv.b0.get()),
      HermesValue::encodeSymbolValue(SymbolID::unsafeCreate(1)),
      HermesValue::fromRaw(0x7ff8000000000000ull),
      HermesValue::fromRaw(0xfff8000000000000ull),
      HermesValue::encodeTrustedNumberValue(+0.0),
      HermesValue::encodeTrustedNumberValue(-0.0),
      HermesValue::encodeTrustedNumberValue(1),
      HermesValue::encodeBoolValue(true),
      HermesValue::encodeBoolValue(false),
      HermesValue::encodeUndefinedValue(),
      HermesValue::encodeNullValue(),
  };
  EXPECT_TRUE(strictEqualityTestInline(values[0], values[1]));
  EXPECT_FALSE(strictEqualityTestInline(values[0], values[2]));
  EXPECT_TRUE(strictEqualityTestInline(values[4], values[5]));
  EXPECT_FALSE(strictEqualityTestInline(values[4], values[6]));
  EXPECT_TRUE(toBooleanInline(values[8]));
  EXPECT_FALSE(toBooleanInline(values[3]));
  EXPECT_FALSE(toBooleanInline(values[7]));
  checkAgainstOutOfLine(values);
}

} // namespace
