/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include <gtest/gtest.h>

#include "hermes/Support/BigIntSupport.h"
#include "hermes/Support/BigIntTestHelpers.h"
#include "llvh/ADT/APInt.h"
#include "llvh/ADT/Optional.h"
#include "llvh/ADT/bit.h"

#include <algorithm>
#include <limits>
#include <random>
#include <sstream>
#include <tuple>
#include <vector>

namespace {

using namespace hermes;
using namespace hermes::bigint;

using Radix = uint32_t;

void sucessfullStringLiteralParsing(
    llvh::ArrayRef<char> src,
    llvh::ArrayRef<char> expected,
    Radix expectedRadix,
    ParsedSign expectedSign) {
  std::string outError;
  uint8_t radix;
  ParsedSign sign;
  auto bigintDigits =
      getStringIntegerLiteralDigitsAndSign(src, radix, sign, &outError);
  EXPECT_TRUE(bigintDigits)
      << "failure to parse '" << src.data() << "': " << outError.data();

  if (bigintDigits) {
    EXPECT_EQ(radix, expectedRadix) << src.data();
    EXPECT_EQ(sign, expectedSign) << src.data();
    EXPECT_EQ(*bigintDigits, expected.data());
  }
}

void failedStringLiteralParsing(llvh::ArrayRef<char> src) {
  std::string outError;
  uint8_t radix;
  ParsedSign sign;
  auto bigintDigits =
      getStringIntegerLiteralDigitsAndSign(src, radix, sign, &outError);
  EXPECT_FALSE(bigintDigits)
      << "'" << src.data() << "' was parsed as " << *bigintDigits;
}

TEST(BigIntTest, getStringIntegerLiteralDigitsAndSignTest) {
  // empty string
  sucessfullStringLiteralParsing("", "0", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing(" ", "0", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing("   ", "0", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing("     ", "0", Radix(10), ParsedSign::None);

  // string of zeros, with and without sign.
  sucessfullStringLiteralParsing("00000", "0", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing("+0000000", "0", Radix(10), ParsedSign::Plus);
  sucessfullStringLiteralParsing("-00", "0", Radix(10), ParsedSign::Minus);

  // simple decimal without sign
  sucessfullStringLiteralParsing("1", "1", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing("     1", "1", Radix(10), ParsedSign::None);
  sucessfullStringLiteralParsing("1      ", "1", Radix(10), ParsedSign::None);

  // simple decimal with a '-' sign
  sucessfullStringLiteralParsing("+1", "1", Radix(10), ParsedSign::Plus);
  sucessfullStringLiteralParsing("      +1", "1", Radix(10), ParsedSign::Plus);
  sucessfullStringLiteralParsing(
      "+1        ", "1", Radix(10), ParsedSign::Plus);
  sucessfullStringLiteralParsing(" +1 ", "1", Radix(10), ParsedSign::Plus);

  // simple decimal with a '-' sign
  sucessfullStringLiteralParsing("-1", "1", Radix(10), ParsedSign::Minus);
  sucessfullStringLiteralParsing(" -1", "1", Radix(10), ParsedSign::Minus);
  sucessfullStringLiteralParsing("-1   ", "1", Radix(10), ParsedSign::Minus);
  sucessfullStringLiteralParsing(
      "    -1    ", "1", Radix(10), ParsedSign::Minus);

  // hex number
  sucessfullStringLiteralParsing("0x1", "1", Radix(16), ParsedSign::None);
  sucessfullStringLiteralParsing("  0x123", "123", Radix(16), ParsedSign::None);
  sucessfullStringLiteralParsing("0X1a  ", "1a", Radix(16), ParsedSign::None);
  sucessfullStringLiteralParsing(
      "   0X1bde    ", "1bde", Radix(16), ParsedSign::None);

  // octal number
  sucessfullStringLiteralParsing("0o1", "1", Radix(8), ParsedSign::None);
  sucessfullStringLiteralParsing("    0o12", "12", Radix(8), ParsedSign::None);
  sucessfullStringLiteralParsing(
      "0O176        ", "176", Radix(8), ParsedSign::None);
  sucessfullStringLiteralParsing(
      "       0O150123          ", "150123", Radix(8), ParsedSign::None);

  // binary number
  sucessfullStringLiteralParsing("0b1", "1", Radix(2), ParsedSign::None);
  sucessfullStringLiteralParsing("   0b10", "10", Radix(2), ParsedSign::None);
  sucessfullStringLiteralParsing(
      "0B11111111100     ", "11111111100", Radix(2), ParsedSign::None);
  sucessfullStringLiteralParsing(
      "0B100000011", "100000011", Radix(2), ParsedSign::None);

  // +/- without digits.
  failedStringLiteralParsing("+");
  failedStringLiteralParsing("-");

  // radix prefix but no digits
  failedStringLiteralParsing("0x");
  failedStringLiteralParsing("0X");
  failedStringLiteralParsing("0o");
  failedStringLiteralParsing("0O");
  failedStringLiteralParsing("0b");
  failedStringLiteralParsing("0B");

  // input can't have the n suffix
  failedStringLiteralParsing("0n");
  failedStringLiteralParsing("1n");
  failedStringLiteralParsing("0x1n");
  failedStringLiteralParsing("0X1n");
  failedStringLiteralParsing("0o1n");
  failedStringLiteralParsing("0O1n");
  failedStringLiteralParsing("0b1n");
  failedStringLiteralParsing("0B1n");

  // leading zeros before radix prefix
  failedStringLiteralParsing("00x1");
  failedStringLiteralParsing("000X1");
  failedStringLiteralParsing("0000o1");
  failedStringLiteralParsing("00000O1");
  failedStringLiteralParsing("000000b1");
  failedStringLiteralParsing("0000000B1");

  // no +/- in non-decimal strings
  failedStringLiteralParsing("+0x1");
  failedStringLiteralParsing("-0X1");
  failedStringLiteralParsing("+0o1");
  failedStringLiteralParsing("-0O1");
  failedStringLiteralParsing("+0b1");
  failedStringLiteralParsing("-0B1");
}

void successfulParseTest(
    llvh::StringRef src,
    llvh::StringRef expected,
    Radix expectedRadix) {
  std::string outError;
  uint8_t radix;
  auto bigintDigits = getNumericValueDigits(src, radix, &outError);
  EXPECT_TRUE(bigintDigits)
      << "failure to parse " << src.data() << ": " << outError.data();

  if (bigintDigits) {
    EXPECT_EQ(radix, expectedRadix) << src.data();
    EXPECT_EQ(*bigintDigits, expected.data());
  }
}

void parsingFailureTest(llvh::StringRef src) {
  std::string outError;
  uint8_t radix;
  auto bigintDigits = getNumericValueDigits(src, radix, &outError);
  EXPECT_FALSE(bigintDigits)
      << src.data() << " was parsed as " << *bigintDigits;
}

TEST(BigIntTest, getNumericValueDigitsTest) {
  // Decimal strings.
  successfulParseTest("0", "0", Radix(10));
  successfulParseTest("1", "1", Radix(10));
  successfulParseTest("12", "12", Radix(10));

  // Binary strings.
  successfulParseTest("0b0", "0", Radix(2));
  successfulParseTest("0b1", "1", Radix(2));

  // octal strings.
  successfulParseTest("0o0", "0", Radix(8));
  successfulParseTest("0o1", "1", Radix(8));

  // hex strings.
  successfulParseTest("0x0", "0", Radix(16));
  successfulParseTest("0x1", "1", Radix(16));

  // Failure cases
  parsingFailureTest(""); // empty string
  parsingFailureTest("1a"); // invalid digit

  parsingFailureTest("0b"); // missing digits and suffix
  parsingFailureTest("0b12"); // invalid digit

  parsingFailureTest("0o"); // missing digits and suffix
  parsingFailureTest("0o119"); // invalid digit

  parsingFailureTest("0x"); // missing digits and suffix
  parsingFailureTest("0x11G"); // invalid digit

  // Separators
  parsingFailureTest("0x01_2345_6789_ABCD_EFab_cdef");
  parsingFailureTest("0X01_2345_6789_ABCD_EFab_cdef");
  parsingFailureTest("0o01_234_567");
  parsingFailureTest("0O01_234_567");
  parsingFailureTest("1_2");
  parsingFailureTest("1_2_3_4_5_6_7_8_9_0_1");
  parsingFailureTest("1234_5678");
  parsingFailureTest("1234_567_9");
  parsingFailureTest("0b1010_1111");
  parsingFailureTest("0B1010_1111");
}

TEST(BigIntTest, numDigitsForSizeInBytesTest) {
  EXPECT_EQ(numDigitsForSizeInBytes(0), 0);

  for (size_t i = 0; i < 3; ++i) {
    for (size_t j = 1; j <= BigIntDigitSizeInBytes; ++j) {
      EXPECT_EQ(numDigitsForSizeInBytes(BigIntDigitSizeInBytes * i + j), i + 1)
          << BigIntDigitSizeInBytes * i + j;
    }
  }
}

TEST(BigIntTest, numDigitsForSizeInBitsTest) {
  EXPECT_EQ(numDigitsForSizeInBits(0), 0);

  for (size_t i = 0; i < 3; ++i) {
    for (size_t j = 1; j <= BigIntDigitSizeInBits; ++j) {
      EXPECT_EQ(numDigitsForSizeInBits(BigIntDigitSizeInBits * i + j), i + 1)
          << BigIntDigitSizeInBits * i + j;
    }
  }
}

TEST(BigIntTest, maxCharsPerDigitInRadixTest) {
  // There are no CHECKs in this test as all possible radix values are
  // enumarated below, and we can static_assert() them. Still, having a separate
  // TEST() case allows grouping these cases together.
#define STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(radix, value) \
  static_assert(                                               \
      maxCharsPerDigitInRadix(radix) == (value),               \
      "Wrong result for maxCharsPerDigitInRadix(" #radix ")")
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(2, 64 / 2);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(3, 64 / 2);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(4, 64 / 4);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(5, 64 / 4);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(6, 64 / 4);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(7, 64 / 4);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(8, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(9, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(10, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(11, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(12, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(13, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(14, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(15, 64 / 8);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(16, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(17, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(18, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(19, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(20, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(21, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(22, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(23, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(24, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(25, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(26, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(27, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(28, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(29, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(30, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(31, 64 / 16);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(32, 64 / 32);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(33, 64 / 32);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(34, 64 / 32);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(35, 64 / 32);
  STATIC_ASSERT_MAX_CHARS_PER_DIGIT_RESULT(36, 64 / 32);
}

TEST(BigIntTest, getSignExtValueTest) {
  // sanity-check some base values.
  static_assert(
      getSignExtValue<uint8_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<uint8_t, uint8_t>(0x80) == 0xff,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int8_t, uint8_t>(0x00) == 0, "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int8_t, uint8_t>(0x80) == -1,
      "Unexpected sign-ext value");

  static_assert(
      getSignExtValue<uint16_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<uint16_t, uint8_t>(0x80) == 0xffff,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int16_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int16_t, uint8_t>(0x80) == -1,
      "Unexpected sign-ext value");

  static_assert(
      getSignExtValue<uint32_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<uint32_t, uint8_t>(0x80) == 0xffffffff,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int32_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int32_t, uint8_t>(0x80) == -1,
      "Unexpected sign-ext value");

  static_assert(
      getSignExtValue<uint64_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<uint64_t, uint8_t>(0x80) == 0xffffffffffffffffull,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int64_t, uint8_t>(0x00) == 0,
      "Unexpected sign-ext value");
  static_assert(
      getSignExtValue<int64_t, uint8_t>(0x80) == -1,
      "Unexpected sign-ext value");

  for (uint32_t i = 0; i < 128; ++i) {
    EXPECT_EQ((getSignExtValue<uint8_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<int8_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<uint16_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<int16_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<uint32_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<int32_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<uint64_t, uint8_t>(i)), 0) << i;
    EXPECT_EQ((getSignExtValue<int64_t, uint8_t>(i)), 0) << i;
  }
  for (uint32_t i = 128; i < 256; ++i) {
    EXPECT_EQ((getSignExtValue<uint8_t, uint8_t>(i)), 0xff) << i;
    EXPECT_EQ((getSignExtValue<int8_t, uint8_t>(i)), -1) << i;
    EXPECT_EQ((getSignExtValue<uint16_t, uint8_t>(i)), 0xffff) << i;
    EXPECT_EQ((getSignExtValue<int16_t, uint8_t>(i)), -1) << i;
    EXPECT_EQ((getSignExtValue<uint32_t, uint8_t>(i)), 0xffffffff) << i;
    EXPECT_EQ((getSignExtValue<int32_t, uint8_t>(i)), -1) << i;
    EXPECT_EQ((getSignExtValue<uint64_t, uint8_t>(i)), 0xffffffffffffffffull)
        << i;
    EXPECT_EQ((getSignExtValue<int64_t, uint8_t>(i)), -1) << i;
  }
}

TEST(BigIntTest, dropExtraSignBitsTest) {
  // Special cases: empty sequence => empty sequence
  EXPECT_TRUE(dropExtraSignBits(llvh::ArrayRef<uint8_t>()).empty());

  // Special cases: sequence of zeros => empty sequence
  EXPECT_TRUE(dropExtraSignBits(llvh::ArrayRef<uint8_t>({0})).empty());

  EXPECT_TRUE(dropExtraSignBits(llvh::ArrayRef<uint8_t>({0, 0})).empty());

  EXPECT_TRUE(dropExtraSignBits(llvh::ArrayRef<uint8_t>({0, 0, 0})).empty());

  EXPECT_TRUE(dropExtraSignBits(llvh::ArrayRef<uint8_t>({0, 0, 0, 0})).empty());

  EXPECT_TRUE(
      dropExtraSignBits(llvh::ArrayRef<uint8_t>({0, 0, 0, 0, 0})).empty());

  EXPECT_EQ(
      dropExtraSignBits(llvh::ArrayRef<uint8_t>({0x7f})),
      llvh::ArrayRef<uint8_t>({0x7f}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>({0x7f, 0x00, 0x00, 0x00, 0x00})),
      llvh::ArrayRef<uint8_t>({0x7f}));

  EXPECT_EQ(
      dropExtraSignBits(llvh::ArrayRef<uint8_t>({0xff, 0xff, 0xff, 0xff})),
      llvh::ArrayRef<uint8_t>({0xff}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>({0xff, 0xff, 0xff, 0xff, 0xff})),
      llvh::ArrayRef<uint8_t>({0xff}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>(
              {0x00,
               0x01,
               0x02,
               0x03,
               0x03,
               0x00,
               0x00,
               0x00,
               0x02,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00})),
      llvh::ArrayRef<uint8_t>(
          {0x00, 0x01, 0x02, 0x03, 0x03, 0x00, 0x00, 0x00, 0x02}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>(
              {0x80,
               0x81,
               0x82,
               0x83,
               0x89,
               0x00,
               0x00,
               0x00,
               0x8a,
               0xff,
               0xff,
               0xff,
               0xff,
               0xff})),
      llvh::ArrayRef<uint8_t>(
          {0x80, 0x81, 0x82, 0x83, 0x89, 0x00, 0x00, 0x00, 0x8a}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>({0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f})),
      llvh::ArrayRef<uint8_t>({0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x7f}));

  EXPECT_EQ(
      dropExtraSignBits(
          llvh::ArrayRef<uint8_t>(
              {0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x00,
               0x80})),
      llvh::ArrayRef<uint8_t>(
          {0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x00,
           0x80}));
}

LeftToRightVector fillDigits(
    uint32_t numDigits,
    llvh::ArrayRef<uint8_t> bytes) {
  // initialize the resulting bytes with 0xdd helps spot bytes that are
  // uninitialized by initWithBytes.
  const BigIntDigitType kUninitialized = 0xddddddddddddddddull;

  // Always request at least 1 digit to avoid passing nullptr to
  // initWithBytes.
  std::vector<BigIntDigitType> result(std::max(1u, numDigits), kUninitialized);
  result.resize(numDigits);

  auto res = initWithBytes(MutableBigIntRef{result.data(), numDigits}, bytes);
  EXPECT_EQ(res, OperationStatus::RETURNED);

  // Create a byte view into result. Note that the number of digits in result is
  // **NOT** result.size(), but rather numDigits (which could have been modified
  // in initWithBytes).
  auto byteView = llvh::makeArrayRef(
      reinterpret_cast<const uint8_t *>(result.data()),
      numDigits * BigIntDigitSizeInBytes);

  // BigInt data is already LSB to MSB, so there's no LeftToRightVector
  // constructor that can be called. Thus create an empty LeftToRightVector and
  // populate its data member directly.
  LeftToRightVector ret;
  ret.data.insert(ret.data.end(), byteView.begin(), byteView.end());
  return ret;
}

TEST(BigIntTest, initWithBytesTest) {
  EXPECT_EQ(fillDigits(0, noDigits()), noDigits());

  EXPECT_EQ(fillDigits(1, noDigits()), noDigits());

  EXPECT_EQ(fillDigits(2, noDigits()), noDigits());

  EXPECT_EQ(fillDigits(1, digit(1, 2)), digit(0, 0, 0, 0, 0, 0, 1, 2));

  EXPECT_EQ(fillDigits(2, digit(1, 2)), digit(0, 0, 0, 0, 0, 0, 1, 2));

  EXPECT_EQ(
      fillDigits(2, digit(0) + digit(0x80, 0, 0, 0, 0, 0, 0, 0)),
      digit(0, 0, 0, 0, 0, 0, 0, 0) + digit(0x80, 0, 0, 0, 0, 0, 0, 0));

  EXPECT_EQ(
      fillDigits(2, digit(0xff) + digit(0x80, 0, 0, 0, 0, 0, 0, 0)),
      digit(0x80, 0, 0, 0, 0, 0, 0, 0));

  EXPECT_EQ(
      fillDigits(2, digit(0x80)),
      digit(0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x80));

  EXPECT_EQ(
      fillDigits(2, digit(1, 2, 3, 4, 5, 6, 7, 8)),
      digit(1, 2, 3, 4, 5, 6, 7, 8));

  EXPECT_EQ(
      fillDigits(2, digit(9) + digit(1, 2, 3, 4, 5, 6, 7, 8)),
      digit(0, 0, 0, 0, 0, 0, 0, 9) + digit(1, 2, 3, 4, 5, 6, 7, 8));
}

TEST(BigIntTest, UniquingBigIntTable) {
  UniquingBigIntTable t;

  EXPECT_TRUE(t.empty());

  auto parse = [](std::string_view str) {
    std::string outError;
    return std::make_pair(
        ParsedBigInt::parsedBigIntFromStringIntegerLiteral(
            llvh::makeArrayRef(str.data(), str.size()), &outError),
        outError);
  };

  const struct {
    const char *str;
    uint32_t expectedIndex;
    LeftToRightVector expectedBytes;
  } kTests[] = {
      {"999999999999999999999999999999999999",
       0,
       LeftToRightVector{
           digit(0x00, 0xc0, 0x97, 0xce, 0x7b, 0xc9, 0x07, 0x15) +
           digit(0xb3, 0x4b, 0x9f, 0x0f, 0xff, 0xff, 0xff, 0xff)}},
      {"1", 1, LeftToRightVector{digit(1)}},
      {"", 2, LeftToRightVector{noDigits()}},
      {"0xaabbccddeeff1122aabbccddeeff1122aabbccddeeff1122",
       3,
       LeftToRightVector{
           digit(0x00) + digit(0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x11, 0x22) +
           digit(0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x11, 0x22) +
           digit(0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff, 0x11, 0x22)}},
      {"-1", 4, LeftToRightVector{digit(0xff)}},
      {"0", 2, LeftToRightVector{noDigits()}},
      {"-999999999999999999999999999999999999",
       5,
       LeftToRightVector{
           digit(0xff, 0x3f, 0x68, 0x31, 0x84, 0x36, 0xf8, 0xea) +
           digit(0x4c, 0xb4, 0x60, 0xf0, 0x00, 0x00, 0x00, 0x01)}},
  };

  auto byIndex = [&t](uint32_t index) {
    auto entries = t.getEntryList();
    assert(index < entries.size() && "bigint index out-of-bounds");
    auto digitsBuffer = t.getDigitsBuffer();
    const auto &entry = entries[index];
    assert(
        entry.offset + entry.length <= digitsBuffer.size() &&
        "bigint table entry out-of-bounds");
    auto byteView =
        llvh::makeArrayRef(digitsBuffer.data() + entry.offset, entry.length);
    LeftToRightVector ret;
    ret.data.insert(ret.data.end(), byteView.begin(), byteView.end());
    return ret;
  };

  for (const auto &test : kTests) {
    auto [maybeParsed, errorStr] = parse(test.str);
    ASSERT_TRUE(maybeParsed)
        << "failed to parse " << test.str << ": " << errorStr;
    EXPECT_EQ(t.addBigInt(*std::move(maybeParsed)), test.expectedIndex);
    EXPECT_EQ(byIndex(test.expectedIndex), test.expectedBytes)
        << "test[" << (&test - kTests) << "].str = " << test.str;
  }
}

TEST(BigIntTest, truncateToSingleDigitTest) {
  constexpr bool signedTruncation = true;
  constexpr bool unsignedTruncation = false;
  std::vector<BigIntDigitType> buffer;
  auto toImmutableRef = [&buffer](LeftToRightVector &&v) {
    buffer.resize(
        std::max<uint32_t>(1u, numDigitsForSizeInBytes(v.data.size())));
    uint32_t numDigits = buffer.size();
    auto res =
        initWithBytes(MutableBigIntRef{buffer.data(), numDigits}, v.data);
    EXPECT_EQ(res, OperationStatus::RETURNED);
    return ImmutableBigIntRef{buffer.data(), numDigits};
  };

  auto lossless = [](BigIntDigitType d) { return std::make_tuple(d, true); };
  auto lossy = [](BigIntDigitType d) { return std::make_tuple(d, false); };
  auto truncateToSingleDigit = [&](ImmutableBigIntRef src,
                                   bool signedTruncation) {
    return std::make_tuple(
        bigint::truncateToSingleDigit(src),
        bigint::isSingleDigitTruncationLossless(src, signedTruncation));
  };

  EXPECT_EQ(
      truncateToSingleDigit(toImmutableRef(noDigits()), unsignedTruncation),
      lossless(0));

  EXPECT_EQ(
      truncateToSingleDigit(toImmutableRef(noDigits()), signedTruncation),
      lossless(0));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(digit(0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff)),
          unsignedTruncation),
      lossless(0x7fffffffffffffffull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(digit(0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff)),
          signedTruncation),
      lossless(0x7fffffffffffffffull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          unsignedTruncation),
      lossy(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          signedTruncation),
      lossless(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x00) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          unsignedTruncation),
      lossless(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x00) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          signedTruncation),
      lossy(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x01) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          unsignedTruncation),
      lossy(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x01) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          signedTruncation),
      lossy(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x01) +
              digit(0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          unsignedTruncation),
      lossy(0x8000000000000000ull));

  EXPECT_EQ(
      truncateToSingleDigit(
          toImmutableRef(
              digit(0x01) +
              digit(0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00) +
              digit(0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00)),
          signedTruncation),
      lossy(0x8000000000000000ull));
}

/// A bigint, stored as its canonical two's complement digits.
using Digits = std::vector<BigIntDigitType>;

/// \return an ImmutableBigIntRef to \p d.
ImmutableBigIntRef toRef(const Digits &d) {
  return ImmutableBigIntRef{d.data(), static_cast<uint32_t>(d.size())};
}

/// \return the canonical form of the two's complement digits \p input.
Digits canonicalize(const Digits &input) {
  // initWithBytes memcpys, so the source must not alias the destination.
  Digits d(input.size());
  uint32_t numDigits = d.size();
  auto res = initWithBytes(
      MutableBigIntRef{d.data(), numDigits},
      llvh::makeArrayRef(
          reinterpret_cast<const uint8_t *>(input.data()),
          input.size() * BigIntDigitSizeInBytes));
  EXPECT_EQ(res, OperationStatus::RETURNED);
  d.resize(numDigits);
  return d;
}

/// \return the bigint whose magnitude is \p magnitude (little-endian digits)
/// and whose sign is negative if \p negative.
Digits fromMagnitude(Digits magnitude, bool negative) {
  magnitude.push_back(0);
  if (negative) {
    llvh::APInt::tcNegate(magnitude.data(), magnitude.size());
  }
  return canonicalize(magnitude);
}

/// \return \p d sign-extended to a \p numBits wide APInt.
llvh::APInt toAPInt(const Digits &d, unsigned numBits) {
  const BigIntDigitType signExt = isNegative(toRef(d)) ? ~0ull : 0ull;
  std::vector<uint64_t> words(numBits / 64, signExt);
  std::copy(d.begin(), d.end(), words.begin());
  return llvh::APInt(numBits, words);
}

/// \return \p v as a canonical bigint.
Digits fromAPInt(const llvh::APInt &v) {
  return canonicalize(Digits(v.getRawData(), v.getRawData() + v.getNumWords()));
}

/// \return a description of \p lhs and \p rhs for test failure messages.
std::string describeOperands(const Digits &lhs, const Digits &rhs) {
  std::ostringstream os;
  os << "lhs = " << bigint::toString(toRef(lhs), 16)
     << "n, rhs = " << bigint::toString(toRef(rhs), 16) << "n";
  return os.str();
}

/// Checks bigint::divide and bigint::remainder against llvh::APInt::sdiv and
/// llvh::APInt::srem, which implement the same truncating semantics. Also
/// checks that lhs == quotient * rhs + remainder, and |remainder| < |rhs|.
void checkDivideAndRemainder(const Digits &lhs, const Digits &rhs) {
  ASSERT_NE(compare(toRef(rhs), 0), 0);

  // One extra digit ensures sdiv can't overflow (e.g., INT_MIN / -1).
  const unsigned numBits =
      (std::max(lhs.size(), rhs.size()) + 1) * BigIntDigitSizeInBits;
  const llvh::APInt lhsAP = toAPInt(lhs, numBits);
  const llvh::APInt rhsAP = toAPInt(rhs, numBits);
  const Digits expectedQuotient = fromAPInt(lhsAP.sdiv(rhsAP));
  const Digits expectedRemainder = fromAPInt(lhsAP.srem(rhsAP));

  Digits quotient(divideResultSize(toRef(lhs), toRef(rhs)));
  uint32_t quotientSize = quotient.size();
  ASSERT_EQ(
      divide(
          MutableBigIntRef{quotient.data(), quotientSize},
          toRef(lhs),
          toRef(rhs)),
      OperationStatus::RETURNED)
      << describeOperands(lhs, rhs);
  quotient.resize(quotientSize);
  EXPECT_EQ(quotient, expectedQuotient) << describeOperands(lhs, rhs);

  // dst can have more digits than needed. Their old contents must be ignored.
  Digits rem(remainderResultSize(toRef(lhs), toRef(rhs)) + 1, ~0ull / 3);
  uint32_t remSize = rem.size();
  ASSERT_EQ(
      remainder(MutableBigIntRef{rem.data(), remSize}, toRef(lhs), toRef(rhs)),
      OperationStatus::RETURNED)
      << describeOperands(lhs, rhs);
  rem.resize(remSize);
  EXPECT_EQ(rem, expectedRemainder) << describeOperands(lhs, rhs);

  // lhs == quotient * rhs + remainder.
  // Keep one backing digit so a zero-sized product doesn't pass a null
  // pointer to memcpy in add.
  uint32_t productSize = multiplyResultSize(toRef(quotient), toRef(rhs));
  Digits product(std::max<uint32_t>(1, productSize));
  ASSERT_EQ(
      multiply(
          MutableBigIntRef{product.data(), productSize},
          toRef(quotient),
          toRef(rhs)),
      OperationStatus::RETURNED);
  product.resize(productSize);
  Digits sum(addResultSize(toRef(product), toRef(rem)));
  uint32_t sumSize = sum.size();
  ASSERT_EQ(
      add(MutableBigIntRef{sum.data(), sumSize}, toRef(product), toRef(rem)),
      OperationStatus::RETURNED);
  sum.resize(sumSize);
  EXPECT_EQ(sum, lhs) << describeOperands(lhs, rhs);

  // |remainder| < |rhs|, and remainder is either zero or has lhs's sign.
  EXPECT_TRUE(rem.empty() || isNegative(toRef(rem)) == isNegative(toRef(lhs)))
      << describeOperands(lhs, rhs);
  EXPECT_TRUE(toAPInt(rem, numBits).abs().ult(rhsAP.abs()))
      << describeOperands(lhs, rhs);
}

/// Checks all sign combinations of the operands with magnitudes \p lhsMag and
/// \p rhsMag.
void checkDivideAndRemainderAllSigns(
    const Digits &lhsMag,
    const Digits &rhsMag) {
  for (bool lhsNeg : {false, true}) {
    for (bool rhsNeg : {false, true}) {
      checkDivideAndRemainder(
          fromMagnitude(lhsMag, lhsNeg), fromMagnitude(rhsMag, rhsNeg));
    }
  }
}

TEST(BigIntTest, divideRemainderErrors) {
  const Digits one = fromMagnitude({1}, false);
  const Digits big = fromMagnitude({1, 2, 3}, true);
  const Digits zero;

  for (const Digits *lhs : {&zero, &one, &big}) {
    Digits dst(divideResultSize(toRef(*lhs), toRef(zero)));
    uint32_t dstSize = dst.size();
    EXPECT_EQ(
        divide(MutableBigIntRef{dst.data(), dstSize}, toRef(*lhs), toRef(zero)),
        OperationStatus::DIVISION_BY_ZERO);
    dstSize = dst.size();
    EXPECT_EQ(
        remainder(
            MutableBigIntRef{dst.data(), dstSize}, toRef(*lhs), toRef(zero)),
        OperationStatus::DIVISION_BY_ZERO);
  }

  Digits dst(divideResultSize(toRef(big), toRef(one)) - 1);
  uint32_t dstSize = dst.size();
  EXPECT_EQ(
      divide(MutableBigIntRef{dst.data(), dstSize}, toRef(big), toRef(one)),
      OperationStatus::DEST_TOO_SMALL);
  dstSize = dst.size();
  EXPECT_EQ(
      remainder(MutableBigIntRef{dst.data(), dstSize}, toRef(big), toRef(one)),
      OperationStatus::DEST_TOO_SMALL);
}

TEST(BigIntTest, divideRemainderEdgeCases) {
  // Digit values around the 32- and 64-bit boundaries.
  const BigIntDigitType kDigits[] = {
      0,
      1,
      2,
      3,
      10,
      0x7fffffffull,
      0x80000000ull,
      0xffffffffull,
      0x100000000ull,
      0x100000001ull,
      0x7fffffffffffffffull,
      0x8000000000000000ull,
      0x8000000000000001ull,
      0xfffffffeffffffffull,
      0xffffffff00000000ull,
      0xffffffffffffffffull,
  };

  // Zero dividend.
  for (BigIntDigitType d : kDigits) {
    if (d != 0) {
      checkDivideAndRemainderAllSigns({}, {d});
    }
  }

  // All 1- and 2-digit combinations of the values above.
  std::vector<Digits> mags;
  for (BigIntDigitType lo : kDigits) {
    mags.push_back({lo});
    for (BigIntDigitType hi : kDigits) {
      mags.push_back({lo, hi});
    }
  }
  for (const Digits &lhs : mags) {
    for (const Digits &rhs : mags) {
      if (compare(toRef(fromMagnitude(rhs, false)), 0) != 0) {
        checkDivideAndRemainderAllSigns(lhs, rhs);
      }
    }
  }

  // Powers of two, as dividends and divisors, including +/-2**(64k - 1),
  // whose two's complement representation is one digit shorter when negative.
  const Digits many = {
      0x0123456789abcdefull,
      0xfedcba9876543210ull,
      0xdeadbeefcafef00dull,
      0x0f0f0f0f0f0f0f0full,
      0x7fffffffffffffffull};
  for (uint32_t bit = 0; bit < 5 * BigIntDigitSizeInBits; ++bit) {
    Digits pow2(bit / BigIntDigitSizeInBits + 1, 0);
    pow2.back() = 1ull << (bit % BigIntDigitSizeInBits);
    checkDivideAndRemainderAllSigns(many, pow2);
    checkDivideAndRemainderAllSigns(pow2, many);
    checkDivideAndRemainderAllSigns(pow2, {3});
    checkDivideAndRemainderAllSigns(pow2, pow2);
  }

  // Equal values, divisor > dividend, and all-ones digits.
  for (uint32_t n = 1; n <= 6; ++n) {
    const Digits ones(n, ~0ull);
    Digits onesPlusOne(n, 0);
    onesPlusOne.push_back(1);
    checkDivideAndRemainderAllSigns(ones, ones);
    checkDivideAndRemainderAllSigns(ones, onesPlusOne);
    checkDivideAndRemainderAllSigns(onesPlusOne, ones);
    checkDivideAndRemainderAllSigns(ones, {~0ull});
    checkDivideAndRemainderAllSigns(ones, {1});
  }

  // Operands and quotients that need all the temporary storage: they have no
  // digit that is only there for the sign. With 40 digits, the storage is
  // allocated on the heap with its exact size, so ASan detects an access after
  // its end.
  Digits large(40, ~0ull);
  large.back() >>= 1;
  checkDivideAndRemainderAllSigns(large, {1});
  checkDivideAndRemainderAllSigns(large, {0, 1});
  checkDivideAndRemainderAllSigns(large, large);

  // Operands for which Knuth's Algorithm D needs its rare "add back" step
  // (D6), found by instrumenting the implementation. They cover divisors that
  // need normalization (with an odd and even number of 32-bit half digits) and
  // ones that don't.
  const std::pair<Digits, Digits> kAddBack[] = {
      {{0x0000000000000003ull, 0x0000000080000000ull},
       {0x0000000000000001ull, 0x0000000020000000ull}},
      {{0x0000000000000003ull, 0x0000000000008000ull},
       {0x0000000000000001ull, 0x0000000000002000ull}},
      {{0x0000000000000003ull, 0xfffffffffffffffeull},
       {0x0000000000000002ull, 0x7fffffffffffffffull}},
      {{0x35e0d3973e628e26ull, 0xdb4e667207d65c9dull, 0x7fffffffffffffffull},
       {0xffffffff00000000ull, 0xffffffffffffffffull}},
      {{0xffffffffffffffffull, 0x7fffffffffffffffull, 0x8000000000000000ull},
       {0x0000000000000001ull, 0x8cbc584b7f7c4877ull, 0x8000000000000000ull}},
      {{0x000000007fffffffull,
        0x00000000fffffffeull,
        0x0000000000000000ull,
        0xffffffff00000000ull},
       {0x0000000000000003ull, 0x000000007fffffffull, 0x00000000ffffffffull}},
  };
  for (const auto &[lhs, rhs] : kAddBack) {
    checkDivideAndRemainderAllSigns(lhs, rhs);
  }
}

TEST(BigIntTest, divideRemainderRandom) {
  std::mt19937_64 rng(0x5eed);

  // Returns a random digit, biased towards values that tend to exercise edge
  // cases in division.
  auto randomDigit = [&rng]() -> BigIntDigitType {
    switch (rng() % 8) {
      case 0:
        return 0;
      case 1:
        return ~0ull;
      case 2:
        return rng() & 0xffffffffull;
      case 3:
        return 0x8000000000000000ull | (rng() % 4);
      default:
        return rng();
    }
  };

  // Returns a random magnitude with \p numDigits digits.
  auto randomMagnitude = [&](uint32_t numDigits) {
    Digits mag(numDigits);
    for (BigIntDigitType &d : mag) {
      d = randomDigit();
    }
    // Sometimes make the most significant 32 bits zero, so the magnitude has
    // an odd number of 32-bit half digits.
    if (numDigits > 0 && rng() % 4 == 0) {
      mag.back() &= 0xffffffffull;
    }
    return mag;
  };

  for (uint32_t i = 0; i < 20000; ++i) {
    const uint32_t lhsDigits = rng() % 11;
    const uint32_t rhsDigits = 1 + rng() % 10;
    // Don't draw both arguments of a call from rng: their order is unspecified.
    const bool lhsNegative = rng() % 2;
    const bool rhsNegative = rng() % 2;
    Digits lhs = fromMagnitude(randomMagnitude(lhsDigits), lhsNegative);
    Digits rhs = fromMagnitude(randomMagnitude(rhsDigits), rhsNegative);
    if (compare(toRef(rhs), 0) == 0) {
      continue;
    }
    checkDivideAndRemainder(lhs, rhs);
    checkDivideAndRemainder(rhs, lhs.empty() ? rhs : lhs);
  }
}

// This class is used to format the output of the CHECK_* macros below so the
// 64-bit payloads are printed as hex values.
class Double {
  uint64_t bits_;

 public:
  // Constructs a Double from a bit pattern.
  template <typename T, std::enable_if_t<std::is_unsigned_v<T>> * = nullptr>
  constexpr /*implicit*/ Double(T value) : bits_(value) {}

  // Constructs a Double from a floating point value.
  template <
      typename T,
      std::enable_if_t<std::is_floating_point_v<T>> * = nullptr>
  /*implicit*/ Double(T value)
      : Double(llvh::bit_cast<uint64_t>(static_cast<double>(value))) {}

  // Used by the EXPECT_EQ macros to compare the operands for equality.
  bool operator==(Double rhs) const {
    return bits_ == rhs.bits_;
  }

  // Global function used to output bits_ as a hex number.
  friend std::ostream &operator<<(std::ostream &out, const Double &d) {
    // Preserves out's formatting flags.
    class OutFlagsPreserver {
     public:
      OutFlagsPreserver(std::ostream &o) : out_(o), flags_(o.flags()) {}
      ~OutFlagsPreserver() {
        out_.flags(flags_);
      }

     private:
      std::ostream &out_;
      std::ostream::fmtflags flags_;
    } outFlagsPreserver(out);

    out << "0x" << std::hex << d.bits_;
    return out;
  }
};

TEST(BigIntTest, toDouble) {
  const Double infinity = std::numeric_limits<double>::infinity();
  const Double neg_infinity = -std::numeric_limits<double>::infinity();
  const Double zero = 0.0;

  // Bit patterns representing the signs for positive and negative IEEE 754
  // 64-bit floating point values.
  constexpr uint64_t positive = 0ull;
  constexpr uint64_t negative = 0x8000000000000000;

  // Returns the biased exponent that represents value already shifted to the
  // correct bit. EXPECTs that value is within the proper range for 64-bit IEEE
  // 754 floating points.
  auto exp = [](int32_t value) {
    EXPECT_LE(0, value + 1023);
    EXPECT_LE(value + 1023, 2047);
    return static_cast<uint64_t>(value + 1023) << 52ull;
  };

  // Returns value. EXPECTs that value fits in 52 bits (the size of the mantissa
  // in an IEEE 754 64-bit floating point).
  auto mantissa = [](uint64_t value) {
    EXPECT_EQ(value & ((1ull << 52ull) - 1ull), value);
    return value;
  };

  // Returns a Double with the given sign, exponent, and mantissa.
  auto makeDouble = [](uint64_t s, uint64_t e, uint64_t m) {
    return Double{s | e | m};
  };

  // Converts the given BigInt to double. EXPECTs that bigint::toDouble returns
  // successfully.
  auto toDouble = [](ImmutableBigIntRef bigint) {
    double ret;
    bigint::OperationStatus s = bigint::toDouble(ret, bigint);
    EXPECT_EQ(bigint::OperationStatus::RETURNED, s);
    return Double{llvh::bit_cast<uint64_t>(ret)};
  };

  // Converts a LeftToRightVector to an Immutable BigInt ref.
  std::vector<BigIntDigitType> buffer;
  auto toImmutableRef = [&buffer](LeftToRightVector &&v) {
    buffer.resize(
        std::max<uint32_t>(1u, numDigitsForSizeInBytes(v.data.size())));
    uint32_t numDigits = buffer.size();
    auto res =
        initWithBytes(MutableBigIntRef{buffer.data(), numDigits}, v.data);
    EXPECT_EQ(res, OperationStatus::RETURNED);
    return ImmutableBigIntRef{buffer.data(), numDigits};
  };

// Include the tests as generated by gen-bigint-todouble-tests.py
#include "BigIntSupportTest_ToDouble.inc"
}

} // namespace
