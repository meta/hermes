/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/UTF16Stream.h"
#include "hermes/Support/UTF8.h"

#include "gtest/gtest.h"
#include "llvh/Support/ConvertUTF.h"

#include <vector>

using namespace hermes;

namespace {

// Verify correct behavior of convertUTF16ToUTF8StringWithSingleSurrogates().
TEST(StringTest, UTF16ToUTF8StringWithSingleSurrogates) {
  auto convert = [](std::initializer_list<char16_t> cs) -> std::vector<char> {
    std::string out;
    std::vector<char16_t> vec(cs);
    convertUTF16ToUTF8WithSingleSurrogates(out, cs);
    return std::vector<char>(out.begin(), out.end());
  };
  auto bytes =
      [](std::initializer_list<unsigned char> cs) -> std::vector<char> {
    return std::vector<char>(cs.begin(), cs.end());
  };
  EXPECT_EQ(bytes({}), convert({}));
  EXPECT_EQ(bytes({'a'}), convert({'a'}));
  EXPECT_EQ(bytes({'a', 'b', 'c', 0, 'd'}), convert({'a', 'b', 'c', 0, 'd'}));
  EXPECT_EQ(bytes({'a', 'b', 'c', 0, 'd'}), convert({'a', 'b', 'c', 0, 'd'}));
  EXPECT_EQ(bytes({'e', 0xCC, 0x81}), convert({'e', 0x0301}));
  EXPECT_EQ(bytes({0xE2, 0x98, 0x83}), convert({0x2603}));

  // UTF-16 encoded U+1F639
  EXPECT_EQ(
      bytes({0xED, 0xA0, 0xBD, 0xED, 0xB8, 0xB9}), convert({0xD83D, 0xDE39}));

  // Unpaired surrogate halves
  EXPECT_EQ(bytes({0xED, 0xA0, 0xBD}), convert({0xD83D}));
  EXPECT_EQ(bytes({'a', 0xED, 0xA0, 0xBD, 'b'}), convert({'a', 0xD83D, 'b'}));
  EXPECT_EQ(bytes({'a', 0xED, 0xB8, 0xB9, 'b'}), convert({'a', 0xDE39, 'b'}));

  // Unpaired trailing surrogate halves
  EXPECT_EQ(bytes({'a', 0xED, 0xA0, 0xBD}), convert({'a', 0xD83D}));
  EXPECT_EQ(bytes({'a', 0xED, 0xB8, 0xB9}), convert({'a', 0xDE39}));
}

// Verify correct behavior of convertUTF16ToUTF8StringWithReplacements().
TEST(StringTest, UTF16ToUTF8StringWithReplacements) {
  auto convert = [](std::initializer_list<char16_t> cs) -> std::vector<char> {
    std::string out;
    std::vector<char16_t> vec(cs);
    convertUTF16ToUTF8WithReplacements(out, cs);
    return std::vector<char>(out.begin(), out.end());
  };
  auto convertWithMaxChars =
      [](std::initializer_list<char16_t> cs,
         size_t maxChars) -> std::pair<std::vector<char>, bool> {
    std::string out;
    std::vector<char16_t> vec(cs);
    bool fullyWritten = convertUTF16ToUTF8WithReplacements(out, cs, maxChars);
    return std::make_pair(
        std::vector<char>(out.begin(), out.end()), fullyWritten);
  };
  auto bytes =
      [](std::initializer_list<unsigned char> cs) -> std::vector<char> {
    return std::vector<char>(cs.begin(), cs.end());
  };
  EXPECT_EQ(bytes({}), convert({}));
  EXPECT_EQ(bytes({'a'}), convert({'a'}));
  EXPECT_EQ(bytes({'a', 'b', 'c', 0, 'd'}), convert({'a', 'b', 'c', 0, 'd'}));
  EXPECT_EQ(bytes({'a', 'b', 'c', 0, 'd'}), convert({'a', 'b', 'c', 0, 'd'}));
  EXPECT_EQ(bytes({'e', 0xCC, 0x81}), convert({'e', 0x0301}));
  EXPECT_EQ(bytes({0xE2, 0x98, 0x83}), convert({0x2603}));

  // UTF-16 encoded U+1F639
  EXPECT_EQ(bytes({0xF0, 0x9F, 0x98, 0xB9}), convert({0xD83D, 0xDE39}));

  // Unpaired surrogate halves
  EXPECT_EQ(bytes({0xEF, 0xBF, 0xBD}), convert({0xD83D}));
  EXPECT_EQ(bytes({'a', 0xEF, 0xBF, 0xBD, 'b'}), convert({'a', 0xD83D, 'b'}));
  EXPECT_EQ(bytes({'a', 0xEF, 0xBF, 0xBD, 'b'}), convert({'a', 0xDE39, 'b'}));

  // Unpaired trailing surrogate halves
  EXPECT_EQ(bytes({'a', 0xEF, 0xBF, 0xBD}), convert({'a', 0xD83D}));
  EXPECT_EQ(bytes({'a', 0xEF, 0xBF, 0xBD}), convert({'a', 0xDE39}));

  // Check that strings are truncated when maxChars is specified.
  // First with normal ASCII strings.
  auto strAndFullyWritten = convertWithMaxChars({'a', 'b', 'c', 0, 'd'}, 3);
  EXPECT_EQ(bytes({'a', 'b', 'c'}), strAndFullyWritten.first);
  EXPECT_EQ(false, strAndFullyWritten.second);

  // Check when maxCharacters is higher than the number of available characters,
  // that it only writes out the max string.
  strAndFullyWritten = convertWithMaxChars({'a', 'b', 'c', 0, 'd'}, 6);
  EXPECT_EQ(bytes({'a', 'b', 'c', 0, 'd'}), strAndFullyWritten.first);
  EXPECT_EQ(true, strAndFullyWritten.second);

  // Make sure it counts the number of Unicode code points, not the number of
  // individual octets.
  strAndFullyWritten = convertWithMaxChars({0xD83D, 0xDE39, 0xD83D, 0xDE39}, 1);
  EXPECT_EQ(bytes({0xF0, 0x9F, 0x98, 0xB9}), strAndFullyWritten.first);
  EXPECT_EQ(false, strAndFullyWritten.second);

  // Check that strings equal to the max length are correctly reported.
  strAndFullyWritten = convertWithMaxChars({'a', 'b', 'c'}, 3);
  EXPECT_EQ(bytes({'a', 'b', 'c'}), strAndFullyWritten.first);
  EXPECT_EQ(true, strAndFullyWritten.second);
}

/// Check convertWellFormedUTF8PrefixToUTF16() on \p input: it must convert as
/// much as llvh::ConvertUTF8toUTF16(), and to the same characters.
void checkWellFormedPrefix(const std::vector<uint8_t> &input) {
  std::vector<char16_t> actual(input.size() + 1, u'!');
  auto [numRead, numWritten] =
      convertWellFormedUTF8PrefixToUTF16(input, actual.data());
  // Nothing is written past the room that the caller must provide.
  ASSERT_LE(numWritten, input.size());
  ASSERT_EQ(u'!', actual[input.size()]);

  std::vector<llvh::UTF16> expected(input.size() + 1);
  const llvh::UTF8 *source = input.data();
  llvh::UTF16 *target = expected.data();
  auto res = llvh::ConvertUTF8toUTF16(
      &source,
      input.data() + input.size(),
      &target,
      target + input.size(),
      llvh::lenientConversion);
  ASSERT_EQ(source - input.data(), (ptrdiff_t)numRead);
  ASSERT_EQ(target - expected.data(), (ptrdiff_t)numWritten);
  ASSERT_EQ(res == llvh::conversionOK, numRead == input.size());
  ASSERT_TRUE(std::equal(expected.data(), target, actual.data()));
}

TEST(StringTest, ConvertWellFormedUTF8PrefixToUTF16) {
  checkWellFormedPrefix({});

  // Every code point, including the surrogates, which are ill-formed.
  for (uint32_t cp = 0; cp <= UNICODE_MAX_VALUE; ++cp) {
    char buf[UTF8CodepointMaxBytes];
    char *end = buf;
    encodeUTF8(end, cp);
    checkWellFormedPrefix(std::vector<uint8_t>(buf, end));
    if (HasFatalFailure())
      FAIL() << "code point " << cp;
  }

  // Every sequence of four of the bytes at the limits of the ranges that
  // matter. Most are ill-formed or incomplete.
  const uint8_t bytes[] = {0x00, 0x7F, 0x80, 0x8F, 0x90, 0x9F, 0xA0,
                           0xBF, 0xC0, 0xC1, 0xC2, 0xDF, 0xE0, 0xE1,
                           0xEC, 0xED, 0xEE, 0xEF, 0xF0, 0xF1, 0xF3,
                           0xF4, 0xF5, 0xF7, 0xF8, 0xFC, 0xFF};
  for (uint8_t a : bytes)
    for (uint8_t b : bytes)
      for (uint8_t c : bytes)
        for (uint8_t d : bytes) {
          checkWellFormedPrefix({a, b, c, d});
          if (HasFatalFailure())
            FAIL() << "bytes " << +a << " " << +b << " " << +c << " " << +d;
        }

  // Sequences at every offset from the blocks of ASCII, followed by runs of
  // every length, complete and cut short.
  for (const char *seq :
       {"\xC3\xA9",
        "\xE2\x80\x99",
        "\xF0\x9F\x91\x8D",
        "\xED\xA0\xBD",
        "\xFF"}) {
    for (size_t before = 0; before != 20; ++before) {
      for (size_t after = 0; after != 20; ++after) {
        std::string str =
            std::string(before, 'a') + seq + std::string(after, 'b') + seq;
        while (!str.empty()) {
          checkWellFormedPrefix(std::vector<uint8_t>(str.begin(), str.end()));
          if (HasFatalFailure())
            FAIL() << "before " << before << " after " << after;
          str.pop_back();
        }
      }
    }
  }
}

TEST(StringTest, IsAllASCIITest) {
  std::vector<uint8_t> ascii = {32, 23, 18};
  std::vector<uint8_t> notAscii = {234, 1, 0};
  EXPECT_TRUE(isAllASCII(ascii));
  EXPECT_FALSE(isAllASCII(notAscii));
  // Check overloads.
  uint8_t asciiArr[] = {1, 3, 14, 54, 19, 124, 13, 43, 127, 19, 0};
  uint8_t partialAsciiArr[] = {1, 3, 14, 54, 219, 124, 13, 43, 127, 19};
  uint8_t noAsciiArr[] = {129, 153, 175, 201, 219, 231, 214, 255, 255, 130};
  EXPECT_TRUE(isAllASCII(std::begin(asciiArr), std::end(asciiArr)));
  EXPECT_FALSE(
      isAllASCII(std::begin(partialAsciiArr), std::end(partialAsciiArr)));
  EXPECT_FALSE(isAllASCII(std::begin(noAsciiArr), std::end(noAsciiArr)));
  EXPECT_TRUE(
      isAllASCII((char *)std::begin(asciiArr), (char *)std::end(asciiArr)));
  EXPECT_FALSE(isAllASCII(
      (char *)std::begin(partialAsciiArr), (char *)std::end(partialAsciiArr)));
  EXPECT_FALSE(
      isAllASCII((char *)std::begin(noAsciiArr), (char *)std::end(noAsciiArr)));
  // Torture test of all possible alignments and lengths.
  for (size_t start = 0; start <= sizeof asciiArr / sizeof *asciiArr; start++) {
    for (size_t end = start; end <= sizeof asciiArr / sizeof *asciiArr; end++) {
      EXPECT_TRUE(isAllASCII(&asciiArr[start], &asciiArr[end]));
    }
  }
  for (size_t start = 0; start <= sizeof noAsciiArr / sizeof *noAsciiArr;
       start++) {
    for (size_t end = start; end <= sizeof noAsciiArr / sizeof *noAsciiArr;
         end++) {
      // Only zero-length substrings are ASCII.
      EXPECT_EQ(start == end, isAllASCII(&noAsciiArr[start], &noAsciiArr[end]));
    }
  }
}

TEST(UTF16StreamTest, EmptyUTF16InputTest) {
  UTF16Stream stream(llvh::ArrayRef<char16_t>{});
  EXPECT_FALSE(stream.hasChar());
}

TEST(UTF16StreamTest, UTF16InputTest) {
  char16_t str16[] = {1, 123, 1234};
  UTF16Stream stream(llvh::ArrayRef<char16_t>(str16, str16 + 3));
  EXPECT_TRUE(stream.hasChar());
  EXPECT_EQ(1, *stream);
  ++stream;
  EXPECT_TRUE(stream.hasChar());
  EXPECT_EQ(123, *stream);
  ++stream;
  EXPECT_TRUE(stream.hasChar());
  EXPECT_EQ(1234, *stream);
  ++stream;
  EXPECT_FALSE(stream.hasChar());
}

TEST(UTF16StreamTest, UTF8InputTest) {
  {
    UTF16Stream stream(llvh::ArrayRef<uint8_t>{});
    EXPECT_FALSE(stream.hasChar());
  }
  {
    uint8_t str8[] = {0xF0, 0x9F, 0x98, 0xB9};
    UTF16Stream stream(llvh::ArrayRef<uint8_t>(str8, str8 + sizeof(str8)));
    EXPECT_TRUE(stream.hasChar());
    EXPECT_EQ(0xD83D, *stream);
    ++stream;
    EXPECT_TRUE(stream.hasChar());
    EXPECT_EQ(0xDE39, *stream);
    ++stream;
    EXPECT_FALSE(stream.hasChar());
  }
  {
    // Single code point that requires two UTF16 units.
    uint8_t surrogates[] = {0xF0, 0x9F, 0x98, 0xB9};
    // String where every non-empty prefix is an odd number of UTF16 units.
    std::vector<uint8_t> str8{'X'};
    // Make it longer than any reasonable chunk size.
    static const int kReps = 123123;
    for (int i = 0; i < kReps; ++i) {
      str8.insert(str8.end(), surrogates, surrogates + sizeof(surrogates));
    }
    UTF16Stream stream(llvh::ArrayRef<uint8_t>(str8.data(), str8.size()));
    EXPECT_TRUE(stream.hasChar());
    EXPECT_EQ('X', *stream);
    ++stream;
    for (int i = 0; i < kReps; ++i) {
      EXPECT_TRUE(stream.hasChar());
      EXPECT_EQ(0xD83D, *stream);
      ++stream;
      EXPECT_TRUE(stream.hasChar());
      EXPECT_EQ(0xDE39, *stream);
      ++stream;
    }
    EXPECT_FALSE(stream.hasChar());
  }
}

TEST(UTF16StreamTest, UTF16Capture) {
  size_t N = 1000;
  std::vector<char16_t> source(N);
  for (size_t i = 0; i < N; i++) {
    source[i] = i;
  }
  UTF16Stream stream(source);
  stream.beginCapture();
  while (stream.hasChar())
    ++stream;
  auto ref = stream.endCapture();
  for (size_t i = 0; i < ref.size(); i++) {
    EXPECT_EQ(source[i], ref[i]);
  }
}

// Test UTF16Stream can handle short utf8 captures
TEST(UTF16StreamTest, ShortUTF8Capture) {
  size_t N = 100;
  std::vector<uint8_t> source(N);
  for (size_t i = 0; i < N; i++) {
    source[i] = i;
  }
  UTF16Stream stream(source);
  stream.beginCapture();
  while (stream.hasChar())
    ++stream;
  auto ref = stream.endCapture();
  for (size_t i = 0; i < ref.size(); i++) {
    EXPECT_EQ(i % 128, ref[i]);
  }
}

// Test UTF16Stream can handle very long utf8  captures
TEST(UTF16StreamTest, LongUTF8Capture) {
  size_t N = 16384;
  std::vector<uint8_t> source(N);
  for (size_t i = 0; i < N; i++) {
    source[i] = i % 128;
  }
  UTF16Stream stream(source);
  stream.beginCapture();
  while (stream.hasChar())
    ++stream;
  auto ref = stream.endCapture();
  for (size_t i = 0; i < ref.size(); i++) {
    EXPECT_EQ(i % 128, ref[i]);
  }
}

size_t countRemainingCharsInStream(UTF16Stream &&str) {
  size_t size = 0;
  while (str.hasChar()) {
    ++size;
    ++str;
  }
  return size;
}

TEST(UTF16StreamTest, MoveTest) {
  char16_t str16[] = {1, 123, 1234};
  UTF16Stream stream(llvh::ArrayRef<char16_t>(str16, str16 + 3));
  EXPECT_EQ(3, countRemainingCharsInStream(std::move(stream)));
}

TEST(UTF16StreamTest, IsUnicodeIDStartTest) {
  EXPECT_TRUE(isUnicodeIDStart(0x2118));
}

} // end anonymous namespace
