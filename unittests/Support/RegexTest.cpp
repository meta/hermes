/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Regex/Regex.h"
#include "hermes/Regex/Executor.h"
#include "hermes/Regex/RegexTraits.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "gtest/gtest.h"

using namespace hermes::regex;

namespace {

using cregex = Regex<UTF16RegexTraits>;
using cmatch = std::vector<CapturedRange>;

bool search(
    const char16_t *start,
    const char16_t *end,
    cmatch &m,
    const cregex &cr,
    constants::MatchFlagType flags = constants::matchDefault) {
  return searchWithBytecode(cr.compile(), start, 0, end - start, &m, flags) ==
      MatchRuntimeResult::Match;
}

bool search(
    const char16_t *str,
    cmatch &m,
    const cregex &cr,
    constants::MatchFlagType flags = constants::matchDefault) {
  return search(
      str, str + std::char_traits<char16_t>::length(str), m, cr, flags);
}

bool search(
    const std::u16string &text,
    cmatch &m,
    const cregex &cr,
    constants::MatchFlagType flags = constants::matchDefault) {
  return search(text.c_str(), m, cr, flags);
}

// Flatten a list of captured ranges into a string representation like:
// "(0-5) (1-3)"
std::string flatten(const std::vector<CapturedRange> &ranges) {
  std::string result;
  for (const auto &range : ranges) {
    if (!result.empty())
      result += " ";
    if (!range.matched()) {
      result += "nm";
    } else {
      result += '(';
      result += std::to_string(range.start);
      result += '-';
      result += std::to_string(range.end);
      result += ')';
    }
  }
  return result;
}

TEST(Regex, RepeatedBracketCompilation) {
  for (auto pattern : {u"[A-Z]+", u"[^A-Z]+", u"[\\u0400-\\u052f]+"}) {
    for (auto flags : {u"", u"i", u"u", u"iu"}) {
      cregex reg(pattern, flags);
      ASSERT_TRUE(reg.valid());
      const auto bytecode = reg.compile();
      EXPECT_EQ(bytecode, reg.compile());
      EXPECT_EQ(bytecode, reg.compile());
    }
  }
}

#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
TEST(Regex, RepeatedUnicodePropertyCompilation) {
  for (auto pattern : {u"[\\p{L}\\p{N}_]+", u"[^\\p{L}\\p{N}_]+"}) {
    for (auto flags : {u"u", u"iu"}) {
      cregex reg(pattern, flags);
      ASSERT_TRUE(reg.valid());
      const auto bytecode = reg.compile();
      EXPECT_EQ(bytecode, reg.compile());
      EXPECT_EQ(bytecode, reg.compile());
    }
  }
}
#endif

TEST(Regex, Short) {
  std::u16string pattern = u"a([0-9]+)b";
  cregex reg(pattern.c_str());
  std::vector<CapturedRange> matchRanges;

  const std::u16string text1 = u"a0b";
  EXPECT_TRUE(search(text1, matchRanges, reg, constants::matchDefault));
  EXPECT_EQ("(0-3) (1-2)", flatten(matchRanges));

  const std::u16string text2 = u"a1234b";
  EXPECT_TRUE(search(text2, matchRanges, reg, constants::matchDefault));
  EXPECT_EQ("(0-6) (1-5)", flatten(matchRanges));
}

MatchRuntimeResult searchResult(
    const char16_t *text,
    const char16_t *pattern,
    const char16_t *flags = u"") {
  cmatch m;
  return searchWithBytecode(
      cregex(pattern, flags).compile(),
      text,
      0,
      std::char_traits<char16_t>::length(text),
      &m,
      constants::matchDefault);
}

TEST(Regex, ExecFail) {
  EXPECT_EQ(
      searchResult(u"", u"(){999999999}"), MatchRuntimeResult::StackOverflow);
  EXPECT_EQ(
      searchResult(u"", u"(?=^){999999999}"),
      MatchRuntimeResult::StackOverflow);
}

/* The following tests are adapted from re.alg.search/ecma.pass.cpp in libc++ */
TEST(Regex, FromLibCXX) {
  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"a")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ab";
    EXPECT_TRUE(search(s, m, cregex(u"ab")));
    EXPECT_EQ("(0-2)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ab";
    EXPECT_FALSE(search(s, m, cregex(u"ba")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"aab";
    EXPECT_TRUE(search(s, m, cregex(u"ab")));
    EXPECT_EQ("(1-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcd";
    EXPECT_TRUE(search(s, m, cregex(u"bc")));
    EXPECT_EQ("(1-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab*c")));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ababc";
    EXPECT_TRUE(search(s, m, cregex(u"(ab)*c")));
    EXPECT_EQ("(0-5) (2-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcdefghijk";
    EXPECT_TRUE(search(s, m, cregex(u"cd((e)fg)hi")));
    EXPECT_EQ("(2-9) (4-7) (4-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcd";
    EXPECT_TRUE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"aabc";
    EXPECT_FALSE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"efabc";
    EXPECT_TRUE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("(2-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"efabcg";
    EXPECT_FALSE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"acc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"acc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcdef";
    EXPECT_TRUE(search(s, m, cregex(u"(.*).*")));
    EXPECT_EQ("(0-6) (0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"bc";
    EXPECT_TRUE(search(s, m, cregex(u"(a*)*")));
    EXPECT_EQ("(0-0) nm", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ(m.size(), 1u);
    EXPECT_EQ("(0-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("(0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbbbc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adec";
    EXPECT_FALSE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefgc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefghc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefghic";
    EXPECT_FALSE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"tournament";
    EXPECT_TRUE(search(s, m, cregex(u"tour|to|tournament")));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"tournamenttotour";
    EXPECT_TRUE(search(s, m, cregex(u"(tour|to|tournament)+")));
    EXPECT_EQ("(0-4) (0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ttotour";
    EXPECT_TRUE(search(s, m, cregex(u"(tour|to|t)+")));
    EXPECT_EQ("(0-7) (3-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"-ab,ab-";
    EXPECT_FALSE(search(s, m, cregex(u"-(.*),\1-")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"-ab,ab-";
    EXPECT_TRUE(search(s, m, cregex(u"-.*,.*-")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"^[a]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"^[ab]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"c";
    EXPECT_TRUE(search(s, m, cregex(u"^[a-f]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"g";
    EXPECT_FALSE(search(s, m, cregex(u"^[a-f]$")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Iraqi";
    EXPECT_TRUE(search(s, m, cregex(u"q[^u]")));
    EXPECT_EQ("(3-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Iraq";
    EXPECT_FALSE(search(s, m, cregex(u"q[^u]")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"01a45cef9";
    EXPECT_TRUE(search(s, m, cregex(u"[ace1-9]*")));
    EXPECT_EQ("(0-0)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"01a45cef9";
    EXPECT_TRUE(search(s, m, cregex(u"[ace1-9]+")));
    EXPECT_EQ("(1-7)", flatten(m));
  }
  {
    const char16_t r[] = u"^[-+]?[0-9]+[CF]$";
    std::ptrdiff_t sr = std::char_traits<char16_t>::length(r);
    using FI = const char16_t *;
    using BI = const char16_t *;
    cregex regex(llvh::ArrayRef<char16_t>(FI(r), FI(r + sr)));
    cmatch m;
    const char16_t s[] = u"-40C";
    std::ptrdiff_t ss = std::char_traits<char16_t>::length(s);
    EXPECT_TRUE(search(BI(s), BI(s + ss), m, regex));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Jeff Jeffs u";
    EXPECT_TRUE(search(s, m, cregex(u"Jeff(?=s\\b)")));
    EXPECT_EQ("(5-9)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Jeffs Jeff";
    EXPECT_TRUE(search(s, m, cregex(u"Jeff(?!s\\b)")));
    EXPECT_EQ("(6-10)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"5%k";
    EXPECT_TRUE(search(s, m, cregex(u"\\d[\\W]k")));
    EXPECT_EQ("(0-3)", flatten(m));
  }

  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"a")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ab";
    EXPECT_TRUE(search(s, m, cregex(u"ab")));
    EXPECT_EQ("(0-2)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ab";
    EXPECT_FALSE(search(s, m, cregex(u"ba")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"aab";
    EXPECT_TRUE(search(s, m, cregex(u"ab")));
    EXPECT_EQ("(1-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcd";
    EXPECT_TRUE(search(s, m, cregex(u"bc")));
    EXPECT_EQ("(1-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab*c")));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ababc";
    EXPECT_TRUE(search(s, m, cregex(u"(ab)*c")));
    EXPECT_EQ("(0-5) (2-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcdefghijk";
    EXPECT_TRUE(search(s, m, cregex(u"cd((e)fg)hi")));
    EXPECT_EQ("(2-9) (4-7) (4-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcd";
    EXPECT_TRUE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"aabc";
    EXPECT_FALSE(search(s, m, cregex(u"^abc")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"efabc";
    EXPECT_TRUE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("(2-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"efabcg";
    EXPECT_FALSE(search(s, m, cregex(u"abc$")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"acc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"acc";
    EXPECT_TRUE(search(s, m, cregex(u"a.c")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abcdef";
    EXPECT_TRUE(search(s, m, cregex(u"(.*).*")));
    EXPECT_EQ("(0-6) (0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"bc";
    EXPECT_TRUE(search(s, m, cregex(u"(a*)*")));
    EXPECT_EQ("(0-0) nm", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("(0-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("(0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbbc";
    EXPECT_TRUE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"abbbbbbc";
    EXPECT_FALSE(search(s, m, cregex(u"ab{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adec";
    EXPECT_FALSE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefgc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-6)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefghc";
    EXPECT_TRUE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"adefghic";
    EXPECT_FALSE(search(s, m, cregex(u"a.{3,5}c")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"tournament";
    EXPECT_TRUE(search(s, m, cregex(u"tour|to|tournament")));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"tournamenttotour";
    EXPECT_TRUE(search(s, m, cregex(u"(tour|to|tournament)+")));
    EXPECT_EQ("(0-4) (0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"ttotour";
    EXPECT_TRUE(search(s, m, cregex(u"(tour|to|t)+")));
    EXPECT_EQ("(0-7) (3-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"-ab,ab-";
    EXPECT_FALSE(search(s, m, cregex(u"-(.*),\1-")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"-ab,ab-";
    EXPECT_TRUE(search(s, m, cregex(u"-.*,.*-")));
    EXPECT_EQ("(0-7)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"^[a]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"a";
    EXPECT_TRUE(search(s, m, cregex(u"^[ab]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"c";
    EXPECT_TRUE(search(s, m, cregex(u"^[a-f]$")));
    EXPECT_EQ("(0-1)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"g";
    EXPECT_FALSE(search(s, m, cregex(u"^[a-f]$")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Iraqi";
    EXPECT_TRUE(search(s, m, cregex(u"q[^u]")));
    EXPECT_EQ("(3-5)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Iraq";
    EXPECT_FALSE(search(s, m, cregex(u"q[^u]")));
    EXPECT_EQ("", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"01a45cef9";
    EXPECT_TRUE(search(s, m, cregex(u"[ace1-9]*")));
    EXPECT_EQ("(0-0)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"01a45cef9";
    EXPECT_TRUE(search(s, m, cregex(u"[ace1-9]+")));
    EXPECT_EQ("(1-7)", flatten(m));
  }
  {
    const char16_t r[] = u"^[-+]?[0-9]+[CF]$";
    std::ptrdiff_t sr = std::char_traits<char16_t>::length(r);
    using FI = const char16_t *;
    using BI = const char16_t *;
    cregex regex(llvh::ArrayRef<char16_t>(FI(r), FI(r + sr)));
    cmatch m;
    const char16_t s[] = u"-40C";
    std::ptrdiff_t ss = std::char_traits<char16_t>::length(s);
    EXPECT_TRUE(search(BI(s), BI(s + ss), m, regex));
    EXPECT_EQ("(0-4)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Jeff Jeffs u";
    EXPECT_TRUE(search(s, m, cregex(u"Jeff(?=s\\b)")));
    EXPECT_EQ("(5-9)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"Jeffs Jeff";
    EXPECT_TRUE(search(s, m, cregex(u"Jeff(?!s\\b)")));
    EXPECT_EQ("(6-10)", flatten(m));
  }
  {
    cmatch m;
    const char16_t s[] = u"5%k";
    EXPECT_TRUE(search(s, m, cregex(u"\\d[\\W]k")));
    EXPECT_EQ("(0-3)", flatten(m));
  }
}

static constants::ErrorType error_for(
    const char16_t *pattern,
    const char16_t *flags = u"") {
  return cregex(pattern, flags).getError();
};

TEST(Regex, Invalid) {
  using namespace constants;
  EXPECT_EQ(error_for(u""), ErrorType::None);
  EXPECT_EQ(error_for(u"abc\\"), ErrorType::EscapeIncomplete);
  EXPECT_EQ(error_for(u"abc\\5"), ErrorType::None);
  EXPECT_EQ(error_for(u"abc\\5def"), ErrorType::None);
  EXPECT_EQ(error_for(u"abc\\99999999999999999999999999def"), ErrorType::None);
  EXPECT_EQ(error_for(u"abc[def"), ErrorType::UnbalancedBracket);
  EXPECT_EQ(error_for(u"abc(def"), ErrorType::UnbalancedParenthesis);
  EXPECT_EQ(error_for(u"abc{3"), ErrorType::None);
  EXPECT_EQ(error_for(u"abc{3,e}"), ErrorType::None);
  EXPECT_EQ(error_for(u"{3,,5}"), ErrorType::None);
  EXPECT_EQ(error_for(u"{3,5}"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"abc{10,3}"), ErrorType::BraceRange);
  EXPECT_EQ(error_for(u"abc[b-a]"), ErrorType::CharacterRange);
  EXPECT_EQ(error_for(u"(*)"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"(+)"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"({1})"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"(?)"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"a"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"gg"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"v"), ErrorType::None);
  EXPECT_EQ(error_for(u"abc", u"vv"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"uv"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"vu"), ErrorType::InvalidFlags);
  EXPECT_EQ(error_for(u"abc", u"dgimsvy"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?=a){1}", u"u"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"(?<=a){1}", u"u"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"(?=a){1}"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?!a){1}"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?<=a){1}"), ErrorType::InvalidRepeat);
}

TEST(Regex, SyntaxFlagsRoundTrip) {
  auto flagsFor = [](const char16_t *str) {
    return SyntaxFlags::fromString(
        llvh::ArrayRef<char16_t>(str, std::char_traits<char16_t>::length(str)));
  };
  auto flags = flagsFor(u"dgimsvy");
  ASSERT_TRUE(flags.hasValue());
  EXPECT_TRUE(flags->unicodeSets);
  EXPECT_FALSE(flags->unicode);
  EXPECT_TRUE(flags->hasEitherUnicodeFlag());
  EXPECT_EQ("dgimsvy", flags->toString().str());
  EXPECT_EQ(flags->toByte(), SyntaxFlags::fromByte(flags->toByte()).toByte());
  EXPECT_TRUE(SyntaxFlags::fromByte(flags->toByte()).unicodeSets);

  auto uflags = flagsFor(u"u");
  ASSERT_TRUE(uflags.hasValue());
  EXPECT_TRUE(uflags->unicode);
  EXPECT_FALSE(uflags->unicodeSets);
  EXPECT_TRUE(uflags->hasEitherUnicodeFlag());
  EXPECT_NE(uflags->toByte(), flags->toByte());

  auto none = flagsFor(u"");
  ASSERT_TRUE(none.hasValue());
  EXPECT_FALSE(none->hasEitherUnicodeFlag());
}

TEST(Regex, UnicodeSetsImpliesUnicode) {
  // The v flag implies all of the u flag's behavior outside of classes.
  cmatch m;
  // Surrogate pairs are matched as a single code point by '.'.
  EXPECT_TRUE(search(u"\U0001F600", m, cregex(u"^.$", u"v")));
  EXPECT_FALSE(search(u"\U0001F600", m, cregex(u"^.$", u"")));
  // Code point escapes with braces are only valid in unicode mode.
  EXPECT_EQ(error_for(u"\\u{1F600}", u"v"), constants::ErrorType::None);
  EXPECT_TRUE(search(u"\U0001F600", m, cregex(u"\\u{1F600}", u"v")));
  // Invalid identity escapes are errors in unicode mode.
  EXPECT_EQ(error_for(u"\\a", u"v"), constants::ErrorType::EscapeInvalid);
  EXPECT_EQ(error_for(u"\\a", u""), constants::ErrorType::None);
  // Lookahead quantifiers are not allowed in unicode mode.
  EXPECT_EQ(error_for(u"(?=a){1}", u"v"), constants::ErrorType::InvalidRepeat);
  // Case folding uses the unicode algorithm: U+212A KELVIN SIGN folds to 'k'.
  EXPECT_TRUE(search(u"\u212A", m, cregex(u"k", u"vi")));
  EXPECT_FALSE(search(u"\u212A", m, cregex(u"k", u"i")));
}

TEST(Regex, UnicodeSetsClassSyntax) {
  using namespace constants;
  auto verr = [](const char16_t *pattern) { return error_for(pattern, u"v"); };
  // ClassSetSyntaxCharacters must be escaped.
  for (const char16_t *p :
       {u"[(]",
        u"[)]",
        u"[{]",
        u"[}]",
        u"[/]",
        u"[-]",
        u"[|]",
        u"[a-]",
        u"[a&&&]"}) {
    EXPECT_EQ(verr(p), ErrorType::InvalidCharacterInClass)
        << testing::PrintToString(p);
  }
  for (const char16_t *p : {u"[[]", u"[]]", uR"([\])", u"[a", u"[[a]"}) {
    EXPECT_EQ(verr(p), ErrorType::UnbalancedBracket)
        << testing::PrintToString(p);
  }
  // Reserved double punctuators and mixed set operations.
  for (const char16_t *p :
       {u"[&&]",    u"[!!]",      u"[##]",      u"[$$]",    u"[%%]",
        u"[**]",    u"[++]",      u"[,,]",      u"[..]",    u"[::]",
        u"[;;]",    u"[<<]",      u"[==]",      u"[>>]",    u"[??]",
        u"[@@]",    u"[^^^]",     u"[``]",      u"[~~]",    u"[_^^]",
        u"[&&&a]",  u"[a&&b--c]", u"[a--b&&c]", u"[ab&&c]", u"[a&&b-c]",
        u"[a-c&&b]"}) {
    EXPECT_EQ(verr(p), ErrorType::InvalidClassSetOperation)
        << testing::PrintToString(p);
  }
  // Ranges must be between two ClassSetCharacters.
  for (const char16_t *p :
       {uR"([\d-a])", uR"([a-\d])", u"[[a]-b]", u"[a-b-c]"}) {
    EXPECT_EQ(verr(p), ErrorType::InvalidCharacterClass)
        << testing::PrintToString(p);
  }
  EXPECT_EQ(verr(u"[b-a]"), ErrorType::CharacterRange);
  // Only CharacterEscape[+UnicodeMode] and reserved punctuators may be
  // escaped.
  for (const char16_t *p :
       {uR"([\B])",
        uR"([\c])",
        uR"([\01])",
        uR"([\a])",
        uR"(\q{a})",
        uR"([\q])"}) {
    EXPECT_EQ(verr(p), ErrorType::EscapeInvalid) << testing::PrintToString(p);
  }
  // Valid syntax.
  for (const char16_t *p :
       {u"[a&b]",
        uR"([a\-b])",
        uR"([\&])",
        u"[]",
        u"[^]",
        uR"([\d&&[0-9]])",
        uR"([\w--[a-z]])",
        u"[[a-c]--b]",
        uR"([\0])",
        uR"([\cA])",
        uR"([\x41])",
        uR"([\u{1F600}])",
        u"[a&&b&&c]",
        u"[a--b--c]",
        u"[[[[a]]]]",
        uR"([\b])",
        uR"([\!\#\%\,\:\;\<\=\>\@\`\~])",
        uR"(\d)",
        uR"(\W)",
        uR"([\s\S])"}) {
    EXPECT_EQ(verr(p), ErrorType::None) << testing::PrintToString(p);
  }
  // Nesting depth limit.
  std::u16string nested = u"[";
  for (unsigned i = 0; i < kMaxClassSetNestingDepth; i++)
    nested += u"[";
  nested += u"a";
  for (unsigned i = 0; i < kMaxClassSetNestingDepth; i++)
    nested += u"]";
  nested += u"]";
  EXPECT_EQ(verr(nested.c_str()), ErrorType::None);
  std::u16string tooNested = u"[" + nested + u"]";
  EXPECT_EQ(verr(tooNested.c_str()), ErrorType::PatternExceedsParseLimits);
  // The same syntax is unaffected in u mode and legacy mode.
  EXPECT_EQ(error_for(u"[(]", u"u"), ErrorType::None);
  EXPECT_EQ(error_for(u"[&&]", u"u"), ErrorType::None);
  EXPECT_EQ(error_for(u"[a&&b]", u""), ErrorType::None);
  EXPECT_EQ(error_for(u"[a--b]", u""), ErrorType::CharacterRange);
}

TEST(Regex, UnicodeSetsClassSemantics) {
  cmatch m;
  auto matches = [&m](
                     const char16_t *pattern,
                     const char16_t *text,
                     const char16_t *flags = u"v") {
    return search(text, m, cregex(pattern, flags));
  };
  // Nested classes and union.
  EXPECT_TRUE(matches(uR"(^[\da-f[xy][^[^z]]]+$)", u"0123456789abcdefxyz"));
  EXPECT_FALSE(matches(uR"([\da-f[xy][^[^z]]])", u"g"));
  // Intersection.
  EXPECT_TRUE(matches(uR"(^[\d&&[02468]]+$)", u"02468"));
  EXPECT_FALSE(matches(uR"([\d&&[02468]])", u"13579"));
  EXPECT_TRUE(matches(uR"(^[\w&&[^a-zA-Z_]]+$)", u"0123456789"));
  EXPECT_FALSE(matches(uR"([\w&&[^a-zA-Z_]])", u"abcXYZ_"));
  EXPECT_TRUE(matches(uR"(^[^\w&&[a-zA-Z_]]+$)", u"0123456789!?"));
  EXPECT_FALSE(matches(uR"([^\w&&[a-zA-Z_]])", u"abcXYZ_"));
  // Subtraction.
  EXPECT_TRUE(matches(u"^[[2-8]--[0-3]--5--[7-9]]+$", u"46"));
  EXPECT_FALSE(matches(u"[[2-8]--[0-3]--5--[7-9]]", u"01235789"));
  EXPECT_TRUE(matches(u"^[[0-57-8]--[1-34]--[5-7]]+$", u"08"));
  EXPECT_FALSE(matches(uR"([\d--[0-9]])", u"0123456789"));
  EXPECT_TRUE(matches(uR"(^[\d--[^02468]]+$)", u"02468"));
  // Empty classes.
  EXPECT_FALSE(matches(u"[]", u"a"));
  EXPECT_TRUE(matches(u"[^]", u"\n"));
  EXPECT_TRUE(matches(u"[[a-c]--[]]", u"b"));
  EXPECT_FALSE(matches(u"[[]&&[a-c]]", u"b"));
  // Class escapes match the full Unicode sets and are materialized.
  EXPECT_TRUE(matches(uR"([\s])", u" "));
  EXPECT_FALSE(matches(uR"([\S])", u" "));
  EXPECT_TRUE(matches(uR"(^\D$)", u"\U0001F600"));
  EXPECT_TRUE(matches(u"^[^a]$", u"\U0001F600"));
  // Lookbehind and loops.
  EXPECT_TRUE(matches(uR"((?<=[\d--5])x)", u"4x"));
  EXPECT_FALSE(matches(uR"((?<=[\d--5])x)", u"5x"));
  EXPECT_TRUE(matches(u"^[[a-c]&&[b-d]]*$", u"bcbc"));
  EXPECT_FALSE(matches(u"^[[a-c]&&[b-d]]+$", u"bca"));

  // Case insensitivity: leaves are case folded before set operations and
  // complement, so results differ from u mode.
  EXPECT_TRUE(matches(uR"(^[\u0100\u0102\u0104\u0106]+$)", u"ĀāĂăĄąĆć", u"vi"));
  EXPECT_FALSE(matches(uR"([\u0100\u0102\u0104\u0106])", u"a", u"vi"));
  EXPECT_TRUE(matches(uR"(^[\w&&[^a-z_]]+$)", u"0123456789", u"vi"));
  EXPECT_FALSE(matches(uR"([\w&&[^a-z_]])", u"A", u"vi"));
  EXPECT_TRUE(matches(uR"(^[K&&\u212A]+$)", u"KkK", u"vi"));
  EXPECT_FALSE(matches(u"[K--k]", u"KkK", u"vi"));
  EXPECT_FALSE(matches(uR"([\u212A--k])", u"KkK", u"vi"));
#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
  EXPECT_FALSE(matches(uR"(\P{ASCII})", u"K", u"vi"));
  EXPECT_TRUE(matches(uR"(\P{ASCII})", u"K", u"ui"));
#endif
  EXPECT_FALSE(matches(u"[^a]", u"A", u"vi"));
  EXPECT_FALSE(matches(u"[^a]", u"A", u"ui"));
  EXPECT_FALSE(matches(uR"(\W)", u"ſ", u"vi"));
  EXPECT_TRUE(matches(uR"(\w)", u"K", u"vi"));
  EXPECT_TRUE(matches(uR"([\w])", u"K", u"vi"));
}

TEST(Regex, UnicodeSetsClassStrings) {
  using namespace constants;
  auto verr = [](const char16_t *pattern) { return error_for(pattern, u"v"); };
  // Early errors.
  EXPECT_EQ(verr(u"[\\q{foo]"), ErrorType::InvalidCharacterInClass);
  EXPECT_EQ(verr(u"[\\q{a-b}]"), ErrorType::InvalidCharacterInClass);
  EXPECT_EQ(verr(u"[\\q{a&&b}]"), ErrorType::InvalidClassSetOperation);
  EXPECT_EQ(verr(u"[\\q{\\w}]"), ErrorType::EscapeInvalid);
  EXPECT_EQ(verr(u"[\\q]"), ErrorType::EscapeInvalid);
  EXPECT_EQ(verr(u"\\q{a}"), ErrorType::EscapeInvalid);
  EXPECT_EQ(verr(u"[\\q{"), ErrorType::UnbalancedBracket);
  for (const char16_t *p :
       {u"[^\\q{foo}]",
        u"[^\\q{}]",
        u"[^[\\q{foo}]]",
        u"[^\\q{foo}&&\\q{bar}]",
        u"[^\\q{foo}--\\q{bar}]",
        u"[^[\\q{ab}--\\q{ab}]]"}) {
    EXPECT_EQ(verr(p), ErrorType::NegatedCharacterClassWithStrings)
        << testing::PrintToString(p);
  }
  for (const char16_t *p :
       {u"[^\\q{a|b|c}]",
        u"[^\\q{foo}&&\\q{bar}&&a]",
        u"[^a--\\q{foo}--\\q{bar}]",
        u"[\\q{}]",
        u"[\\q{|}]",
        u"[\\q{a\\-b|\\b\\&}]"}) {
    EXPECT_EQ(verr(p), ErrorType::None) << testing::PrintToString(p);
  }

  cmatch m;
  auto matchOf = [&m](
                     const char16_t *pattern,
                     const char16_t *text,
                     const char16_t *flags = u"v") {
    if (!search(text, m, cregex(pattern, flags)))
      return std::string("nomatch");
    return flatten(m);
  };
  // Longest strings first, then single characters, then the empty string.
  EXPECT_EQ("(0-3)", matchOf(u"[a-c\\q{W|xy|xyz}]", u"xyzabc"));
  EXPECT_EQ("(0-3)", matchOf(u"[a-c\\q{W|xyz|xy}]", u"xyzabc"));
  EXPECT_EQ("(0-1)", matchOf(u"[\\q{W|}a-c]", u"abc"));
  EXPECT_EQ("(0-0)", matchOf(u"[\\q{}]", u"foo"));
  EXPECT_EQ("(0-3)", matchOf(u"[\\q{abc|ab}]c", u"abc"));
  EXPECT_EQ("(0-2)", matchOf(u"^[\\q{ab|a}b]$", u"ab"));
  // Set operations on strings.
  EXPECT_EQ("(0-3)", matchOf(u"^[\\q{foo|bar|0|5}&&\\q{bar}]$", u"bar"));
  EXPECT_EQ("nomatch", matchOf(u"^[\\q{foo|bar|0|5}&&\\q{bar}]$", u"foo"));
  EXPECT_EQ("(0-1)", matchOf(u"^[\\q{foo|bar|0|5}&&\\d]$", u"5"));
  EXPECT_EQ("nomatch", matchOf(u"^[\\q{foo|bar|0|5}--\\q{foo}]$", u"foo"));
  EXPECT_EQ("(0-3)", matchOf(u"^[\\q{foo|bar|0|5}--\\d]$", u"bar"));
  EXPECT_EQ("nomatch", matchOf(u"^[\\q{foo|bar|0|5}--\\d]$", u"5"));
  EXPECT_EQ("nomatch", matchOf(u"[[a-c\\q{foo}]&&[]]", u"foo"));
  // Case folding applies to strings.
  EXPECT_EQ("(0-3)", matchOf(u"^[\\q{foo|bar}&&\\q{bAr}]$", u"BAR", u"vi"));
  EXPECT_EQ("nomatch", matchOf(u"^[\\q{foo|bar}--\\q{FoO}]$", u"FOO", u"vi"));
  EXPECT_EQ("(0-2)", matchOf(u"[\\q{ab}]", u"AB", u"vi"));
  EXPECT_EQ("nomatch", matchOf(u"[\\q{ab}]", u"AB", u"v"));
  // Lookbehind, loops, captures.
  EXPECT_EQ("(2-3)", matchOf(u"(?<=[\\q{ab|b}])c", u"abc"));
  EXPECT_EQ("nomatch", matchOf(u"(?<=[\\q{ab|b}])c", u"xac"));
  EXPECT_EQ("nomatch", matchOf(u"(?<![\\q{ab}])c", u"abc"));
  EXPECT_EQ("(0-6)", matchOf(u"[\\q{ab|cd}]+", u"abcdab"));
  EXPECT_EQ("(0-4)", matchOf(u"[\\q{ab}]*", u"ababx"));
  EXPECT_EQ("(0-0)", matchOf(u"[\\q{}]*", u"x"));
  EXPECT_EQ("(0-4) (0-2)", matchOf(u"([\\q{ab|c}])\\1", u"abab"));
  // Astral strings.
  EXPECT_EQ(
      "(1-5)",
      matchOf(
          u"[\\q{\U0001F600\U0001F601|\U0001F602}]", u"x\U0001F600\U0001F601"));
  EXPECT_EQ(
      "nomatch", matchOf(u"^[\\q{\U0001F600\U0001F601}]$", u"\U0001F600"));
}

#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
TEST(Regex, UnicodeSetsPropertiesOfStrings) {
  using namespace constants;
  auto verr = [](const char16_t *pattern) { return error_for(pattern, u"v"); };
  for (const char16_t *p :
       {u"\\p{Basic_Emoji}",
        u"\\p{Emoji_Keycap_Sequence}",
        u"\\p{RGI_Emoji_Modifier_Sequence}",
        u"\\p{RGI_Emoji_Flag_Sequence}",
        u"\\p{RGI_Emoji_Tag_Sequence}",
        u"\\p{RGI_Emoji_ZWJ_Sequence}",
        u"\\p{RGI_Emoji}",
        u"[\\p{RGI_Emoji}--\\p{ASCII}]",
        u"[^\\p{RGI_Emoji}&&\\p{ASCII}]"}) {
    EXPECT_EQ(verr(p), ErrorType::None) << testing::PrintToString(p);
    // Properties of strings are not valid without the v flag.
    EXPECT_EQ(error_for(p, u"u"), ErrorType::InvalidPropertyName)
        << testing::PrintToString(p);
  }
  for (const char16_t *p :
       {u"\\P{Basic_Emoji}",
        u"\\P{RGI_Emoji}",
        u"[\\P{RGI_Emoji}]",
        u"[^\\p{Basic_Emoji}]",
        u"[^[\\p{RGI_Emoji}]]",
        u"[^\\p{RGI_Emoji}--\\p{ASCII}]"}) {
    EXPECT_EQ(verr(p), ErrorType::NegatedCharacterClassWithStrings)
        << testing::PrintToString(p);
  }
  EXPECT_EQ(verr(u"\\p{RGI_Emoji=Yes}"), ErrorType::InvalidPropertyName);
  EXPECT_EQ(verr(u"\\p{rgi_emoji}"), ErrorType::InvalidPropertyName);

  cmatch m;
  auto matchOf = [&m](
                     const char16_t *pattern,
                     const char16_t *text,
                     const char16_t *flags = u"v") {
    if (!search(text, m, cregex(pattern, flags)))
      return std::string("nomatch");
    return flatten(m);
  };
  // Flag of Belgium: two regional indicators, four code units.
  const char16_t *belgium = u"\U0001F1E7\U0001F1EA";
  EXPECT_EQ("(0-4)", matchOf(u"^\\p{RGI_Emoji_Flag_Sequence}$", belgium));
  EXPECT_EQ("(0-4)", matchOf(u"^\\p{RGI_Emoji}$", belgium));
  EXPECT_EQ("nomatch", matchOf(u"^\\p{RGI_Emoji}$", u"\U0001F1E7"));
  EXPECT_EQ("nomatch", matchOf(u"^\\p{Basic_Emoji}$", belgium));
  // Man health worker with a skin tone: a ZWJ sequence whose prefix is a
  // modifier sequence. The longest string matches first.
  const char16_t *worker = u"\U0001F468\U0001F3FE‍⚕️";
  EXPECT_EQ("(0-7)", matchOf(u"\\p{RGI_Emoji}", worker));
  EXPECT_EQ("(0-7)", matchOf(u"\\p{RGI_Emoji_ZWJ_Sequence}", worker));
  EXPECT_EQ("(0-4)", matchOf(u"\\p{RGI_Emoji_Modifier_Sequence}", worker));
  EXPECT_EQ("(0-7)", matchOf(u"^\\p{RGI_Emoji}+$", worker));
  // Basic_Emoji has single code points and sequences ending in U+FE0F.
  EXPECT_EQ("(0-1)", matchOf(u"^\\p{Basic_Emoji}$", u"⌚"));
  EXPECT_EQ("(0-2)", matchOf(u"^\\p{Basic_Emoji}$", u"©️"));
  EXPECT_EQ("nomatch", matchOf(u"^\\p{Basic_Emoji}$", u"©"));
  EXPECT_EQ("(0-3)", matchOf(u"^\\p{Emoji_Keycap_Sequence}$", u"#️⃣"));
  // Set operations.
  EXPECT_EQ("nomatch", matchOf(u"[\\p{RGI_Emoji}--\\p{ASCII}]", u"abc#"));
  EXPECT_EQ("nomatch", matchOf(u"^[\\p{Basic_Emoji}--\\q{©️}]$", u"©️"));
  EXPECT_EQ(
      "(0-4)",
      matchOf(u"^[\\p{RGI_Emoji}&&\\p{RGI_Emoji_Flag_Sequence}]$", belgium));
  EXPECT_EQ(
      "nomatch",
      matchOf(u"^[\\p{RGI_Emoji}&&\\p{RGI_Emoji_Flag_Sequence}]$", worker));
  // Lookbehind and case insensitivity.
  EXPECT_EQ(
      "(4-5)", matchOf(u"(?<=\\p{RGI_Emoji})x", u"\U0001F1E7\U0001F1EAx"));
  EXPECT_EQ("(0-4)", matchOf(u"^\\p{RGI_Emoji}$", belgium, u"vi"));
}
#endif

TEST(Regex, InvalidFromLibCXX) {
  using namespace constants;
  const char16_t *pat1 = u"a(b)c\\1234";
  EXPECT_EQ(
      cregex(llvh::ArrayRef<char16_t>(pat1, pat1 + 7)).getError(),
      ErrorType::None);

  EXPECT_EQ(error_for(u"[\\a]"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\a"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\"), ErrorType::EscapeIncomplete);
  EXPECT_EQ(error_for(u"[\\e]"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\e"), ErrorType::None);
  EXPECT_EQ(error_for(u"[\\c:]"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\c:"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\c"), ErrorType::None);
  EXPECT_EQ(error_for(u"[\\cA]"), ErrorType::None);
  EXPECT_EQ(error_for(u"[\\CA]"), ErrorType::None);
  EXPECT_EQ(error_for(u"\\cA"), ErrorType::None);

  EXPECT_EQ(error_for(u"?a"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"*a"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"+a"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"{a"), ErrorType::None);

  EXPECT_EQ(error_for(u"?(a+)"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"*(a+)"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"+(a+)"), ErrorType::InvalidRepeat);
  EXPECT_EQ(error_for(u"{(a+)"), ErrorType::None);
}

TEST(RegExp, RangeChecks) {
  using namespace constants;
  EXPECT_EQ(error_for(u"[a-b]"), ErrorType::None);
  EXPECT_EQ(error_for(u"[b-a]"), ErrorType::CharacterRange);
  EXPECT_EQ(error_for(u"[\\uD800-\\uDFFF]"), ErrorType::None);
  EXPECT_EQ(error_for(u"[\\uDFFF-\\uD800]"), ErrorType::CharacterRange);
  // In the following we are required to interpret - as a ClassAtom and not
  // part of a range.
  EXPECT_EQ(error_for(u"[a\\s-b]"), ErrorType::None);
  EXPECT_EQ(error_for(u"[x-\\S]"), ErrorType::None);
  EXPECT_EQ(error_for(u"[\\d-\\S]"), ErrorType::None);
}

static bool regexIsAnchored(
    const char16_t *pattern,
    const char16_t *flags = u"") {
  return cregex(pattern, flags).matchConstraints() &
      MatchConstraintAnchoredAtStart;
}

static bool regexIsNonASCII(
    const char16_t *pattern,
    const char16_t *flags = u"") {
  return cregex(pattern, flags).matchConstraints() & MatchConstraintNonASCII;
}

TEST(Regex, LineStartAnchoring) {
  EXPECT_TRUE(regexIsAnchored(u"^abc"));
  EXPECT_TRUE(regexIsAnchored(u"abc^"));
  EXPECT_TRUE(regexIsAnchored(u"abc^"));
  EXPECT_TRUE(regexIsAnchored(u"abc^|^def"));
  EXPECT_TRUE(regexIsAnchored(u"abc^|^def"));
  EXPECT_TRUE(regexIsAnchored(u"^foo|^bar|^baz"));
  EXPECT_TRUE(regexIsAnchored(u"(^bar)"));
  EXPECT_TRUE(regexIsAnchored(u"(?=^bar)\\w+"));
  EXPECT_FALSE(regexIsAnchored(u"(?!^bar)\\w+"));
  EXPECT_FALSE(regexIsAnchored(u"(?=^bar)|\\w+"));
  EXPECT_FALSE(regexIsAnchored(u"abc"));
  EXPECT_FALSE(regexIsAnchored(u"abc|^def"));
  EXPECT_FALSE(regexIsAnchored(u"abc^|^def|\\w"));
  EXPECT_FALSE(regexIsAnchored(u"abc^", u"m"));
  EXPECT_FALSE(regexIsAnchored(u"abc", u"m"));
}

TEST(Regex, NonASCII) {
  EXPECT_TRUE(regexIsNonASCII(u"ab\xFF"));
  EXPECT_TRUE(regexIsNonASCII(u"ab(?:\xFF)"));
  EXPECT_TRUE(regexIsNonASCII(u"[\xFE]"));
  EXPECT_FALSE(regexIsNonASCII(u"[0\xFE]"));
  EXPECT_FALSE(regexIsNonASCII(u"[^\xFE]"));
  EXPECT_FALSE(regexIsNonASCII(u"[\\w\xFE]"));
  EXPECT_FALSE(regexIsNonASCII(u"[\x7F\xFE]"));
  EXPECT_FALSE(regexIsNonASCII(u"abFF"));
  EXPECT_FALSE(regexIsNonASCII(u"^abFF"));
  EXPECT_FALSE(regexIsNonASCII(u"ab(\xFF|c)"));

  // This regex will take a very long time unless we exploit the non-ASCII
  // optimization.

  const std::u16string ascii = u"This is a pretty long all-ASCII string";
  cmatch matchRanges;
  EXPECT_FALSE(search(
      ascii,
      matchRanges,
      cregex(u"(((.*)*)*)*\xFF"),
      constants::matchInputAllAscii));
  EXPECT_FALSE(search(
      ascii,
      matchRanges,
      cregex(u"(?!(((.*)*)*)*\xFF)abc"),
      constants::matchInputAllAscii));
}

/// \return the start filter in the header of \p bytecode as a string:
/// "none" if absent; otherwise the ASCII members as hex ranges in
/// increasing order, then "nonascii" if StartFilterNonASCII is set, then
/// "single" if StartFilterSingleChar is set; "empty" for a present filter
/// with no members. Checks that StartFilterSingleChar and startChar agree
/// with the bitmap.
std::string describeStartFilter(const std::vector<uint8_t> &bytecode) {
  RegexBytecodeHeader header;
  EXPECT_GE(bytecode.size(), sizeof(header));
  std::memcpy(&header, bytecode.data(), sizeof(header));
  if (!(header.startFlags & StartFilterPresent)) {
    EXPECT_EQ(0u, header.startFlags);
    return "none";
  }
  std::string out;
  unsigned count = 0;
  for (uint32_t u = 0; u < 128;) {
    if (!startSetHasASCII(header, u)) {
      ++u;
      continue;
    }
    uint32_t last = u;
    while (last + 1 < 128 && startSetHasASCII(header, last + 1))
      ++last;
    char buf[16];
    if (last == u)
      snprintf(buf, sizeof(buf), "0x%02x", u);
    else
      snprintf(buf, sizeof(buf), "0x%02x-0x%02x", u, last);
    if (!out.empty())
      out += ' ';
    out += buf;
    count += last - u + 1;
    u = last + 1;
  }
  if (header.startFlags & StartFilterNonASCII) {
    if (!out.empty())
      out += ' ';
    out += "nonascii";
  }
  const bool single = header.startFlags & StartFilterSingleChar;
  EXPECT_EQ(count == 1, single) << out;
  if (single) {
    EXPECT_TRUE(startSetHasASCII(header, header.startChar)) << out;
    out += " single";
  }
  return out.empty() ? "empty" : out;
}

/// \return describeStartFilter() of the regex \p pattern with \p flags.
std::string startFilterOf(
    const std::u16string &pattern,
    const char16_t *flags = u"") {
  cregex re(pattern.c_str(), flags);
  EXPECT_TRUE(re.valid());
  if (!re.valid())
    return "invalid";
  return describeStartFilter(re.compile());
}

/// \return \p depth nested capture groups around the pattern "a".
std::u16string nestedGroups(unsigned depth) {
  return std::u16string(depth, u'(') + u"a" + std::u16string(depth, u')');
}

TEST(Regex, StartFilterHeader) {
  // Literals. /abc/ is coalesced into one MatchCharNode.
  EXPECT_EQ("0x61 single", startFilterOf(u"abc"));
  EXPECT_EQ("0x61 single", startFilterOf(u"(){999999999}a"));

  // Case folding: both cases of an ASCII letter; under /iu also every
  // non-ASCII unit, for U+017F -> 's' and U+212A -> 'k'.
  EXPECT_EQ("0x41 0x61", startFilterOf(u"a", u"i"));
  EXPECT_EQ("0x41 0x61 nonascii", startFilterOf(u"a", u"iu"));
  EXPECT_EQ("0x53 0x73 nonascii", startFilterOf(u"s", u"iu"));
  EXPECT_EQ("0x4b 0x6b nonascii", startFilterOf(u"k", u"iu"));
  EXPECT_EQ("0x53 0x73", startFilterOf(u"s", u"i"));
  EXPECT_EQ("nonascii", startFilterOf(u"\\u017f", u"i"));
  EXPECT_EQ("0x53 0x73 nonascii", startFilterOf(u"\\u017f", u"iu"));

  // Alternation, including an empty alternative.
  EXPECT_EQ("0x61 0x63", startFilterOf(u"ab|cd"));
  EXPECT_EQ("none", startFilterOf(u"a|"));

  // Loops, including one that never runs and a lazy one.
  EXPECT_EQ("0x78-0x79", startFilterOf(u"x*y"));
  EXPECT_EQ("0x78 single", startFilterOf(u"x+y"));
  EXPECT_EQ("0x61-0x62", startFilterOf(u"a{0}b"));
  EXPECT_EQ("0x61-0x62", startFilterOf(u"a*?b"));
  EXPECT_EQ("0x61-0x62", startFilterOf(u"(a|)b"));

  // Zero-width nodes are transparent; lookarounds are not descended into.
  EXPECT_EQ("0x61 single", startFilterOf(u"^a"));
  EXPECT_EQ("0x61 single", startFilterOf(u"\\ba"));
  EXPECT_EQ("0x61 single", startFilterOf(u"(?=b)a"));
  EXPECT_EQ("0x61 single", startFilterOf(u"(?!b)a"));
  EXPECT_EQ("0x61 single", startFilterOf(u"(?<=b)a"));
  EXPECT_EQ("none", startFilterOf(u"\\b"));

  // A back-reference first gives up; after a consuming node it is never
  // reached.
  EXPECT_EQ("none", startFilterOf(u"\\1(a)"));
  EXPECT_EQ("none", startFilterOf(u"(?=(a))\\1"));
  EXPECT_EQ("0x61 single", startFilterOf(u"(a)\\1"));
  EXPECT_EQ("none", startFilterOf(u"(?<=(a))\\1"));
  EXPECT_EQ("none", startFilterOf(u"(?<=(a))\\1b"));

  // Any character.
  EXPECT_EQ("0x00-0x09 0x0b-0x0c 0x0e-0x7f nonascii", startFilterOf(u"."));
  EXPECT_EQ("0x00-0x7f nonascii", startFilterOf(u".", u"s"));

  // Brackets and classes: exact on ASCII, a superset on non-ASCII.
  EXPECT_EQ("0x61-0x63", startFilterOf(u"[a-c]"));
  EXPECT_EQ("0x00-0x60 0x62-0x7f nonascii", startFilterOf(u"[^a]"));
  EXPECT_EQ("0x30-0x39", startFilterOf(u"\\d"));
  EXPECT_EQ("0x30-0x39", startFilterOf(u"[\\d]"));
  EXPECT_EQ("0x00-0x2f 0x3a-0x7f nonascii", startFilterOf(u"\\D"));
  EXPECT_EQ(
      "0x30-0x39 0x41-0x5a 0x5f 0x61-0x7a nonascii", startFilterOf(u"\\w"));
  EXPECT_EQ("0x09-0x0d 0x20 nonascii", startFilterOf(u"\\s"));
  EXPECT_EQ(
      "0x00-0x2f 0x3a-0x40 0x5b-0x5e 0x60 0x7b-0x7f nonascii",
      startFilterOf(u"\\W", u"iu"));
  EXPECT_EQ(
      "0x30-0x39 0x41-0x5a 0x5f 0x61-0x7a nonascii",
      startFilterOf(u"\\w", u"iu"));
  EXPECT_EQ("0x09-0x0d 0x20 nonascii", startFilterOf(u"[\\s\u00e9]"));
  EXPECT_EQ("0x61 nonascii single", startFilterOf(u"[a\\u00e9]"));
  EXPECT_EQ("0x41-0x5a 0x61-0x7a", startFilterOf(u"[a-z]", u"i"));
  EXPECT_EQ("0x41-0x5a 0x61-0x7a nonascii", startFilterOf(u"[a-z]", u"iu"));
  // An empty bracket rejects every unit; a full one keeps non-ASCII units.
  EXPECT_EQ("empty", startFilterOf(u"[]"));
  EXPECT_EQ("0x00-0x7f nonascii", startFilterOf(u"[^]"));
#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
  // Property escapes are ranges added by the parser, not classes.
  EXPECT_EQ("0x41-0x5a nonascii", startFilterOf(u"\\p{Lu}", u"u"));
  EXPECT_EQ("0x00-0x40 0x5b-0x7f nonascii", startFilterOf(u"\\P{Lu}", u"u"));
  EXPECT_EQ("0x41-0x5a 0x61-0x7a nonascii", startFilterOf(u"\\p{Lu}", u"iu"));
#endif

  // Surrogates under /u: an astral literal starts with its high surrogate;
  // a lone surrogate is itself non-ASCII.
  EXPECT_EQ("nonascii", startFilterOf(u"\\u{1F600}", u"u"));
  EXPECT_EQ("nonascii", startFilterOf(u"\\uD83D", u"u"));

  // Modifier groups make icase node-local.
  EXPECT_EQ("0x41 0x61", startFilterOf(u"(?i:a)b"));
  EXPECT_EQ("0x61 single", startFilterOf(u"a(?i:b)"));

  // The depth cap: the innermost list of N nested groups is at depth N.
  EXPECT_EQ("0x61 single", startFilterOf(nestedGroups(63)));
  EXPECT_EQ("none", startFilterOf(nestedGroups(64)));
  EXPECT_EQ("none", startFilterOf(nestedGroups(100)));
}

/// \return the outcome of searching \p text (\p length units) for
/// \p bytecode from \p start with \p flags: "nomatch", "overflow", or
/// "match" and the captures.
template <typename CharT>
std::string searchOutcome(
    const std::vector<uint8_t> &bytecode,
    const CharT *text,
    uint32_t length,
    uint32_t start,
    constants::MatchFlagType flags) {
  cmatch m;
  switch (searchWithBytecode(bytecode, text, start, length, &m, flags)) {
    case MatchRuntimeResult::Match:
      return "match " + flatten(m);
    case MatchRuntimeResult::NoMatch:
      return "nomatch";
    case MatchRuntimeResult::StackOverflow:
      return "overflow";
  }
  return "?";
}

/// \return \p s with each non-ASCII code unit written as \uXXXX.
std::string printable(const std::u16string &s) {
  std::string out;
  for (char16_t c : s) {
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else {
      char buf[8];
      snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
      out += buf;
    }
  }
  return out;
}

/// \return \p s with each byte >= 0x80 written as \xXX.
std::string printableBytes(const std::string &s) {
  std::string out;
  for (char c : s) {
    const unsigned u = static_cast<unsigned char>(c);
    if (u < 0x80) {
      out += c;
    } else {
      char buf[8];
      snprintf(buf, sizeof(buf), "\\x%02x", u);
      out += buf;
    }
  }
  return out;
}

/// Check that the start filter of \p pattern with \p flags never changes a
/// search result: over UTF-16, ASCII and other byte inputs, at every start
/// index, with and without matchOnlyAtStart (sticky), the filtered search
/// and the unfiltered one (matchNoStartFilter) give the same outcome,
/// unless the unfiltered one overflows: a position the filter skips could
/// spend backtracking budget before its first unit is tested.
void expectStartFilterTransparent(
    const std::u16string &pattern,
    const std::u16string &flags) {
  // Case folds to ASCII (U+017F, U+212A), line terminators, a surrogate
  // pair, lone surrogates, Latin-1, and ASCII units held as UTF-16.
  // \x escapes are split so no hex digit follows them.
  static const std::u16string utf16Inputs[] = {
      u"xaAbsSkK\u017f\u212a",
      u"b\u2028a\nc\rd e\tf_9",
      u"\xD83D\xDE00"
      u"a"
      u"\xD83D\xDE00",
      u"a\xD83D"
      u"b\xDE00"
      u"c",
      u"\u00e9\u00c9x1_9",
      u"abcAB 1\nxyz",
      // More than kMaxStartFilterPasses passing units, then a gap: the
      // search must resume at the unit right after the gap.
      u"aaaaaaaaaaaaaaaaaaaazabczaab",
      // The only 'a' is the last unit.
      u"bcdefa",
      u"",
  };
  static const std::string asciiInputs[] = {
      "xaAbsSkK",
      "b a\nc\rd\te_9",
      "abcabd012_",
      "aaaaaaaaaaaaaaaaaaaazabczaab",
      "bcdefa",
      "",
  };
  // Inputs of the char path that are not 7-bit, like the UTF-8 text the
  // dependency extractor passes: units >= 0x80, searched without
  // matchInputAllAscii. \x escapes are split so no hex digit follows them.
  static const std::string byteInputs[] = {
      "caf\xc3\xa9 x\xe9y\x80",
      "\xe2\x80\xa8"
      "a\xff"
      "b",
  };
  cregex re(pattern.c_str(), flags.c_str());
  ASSERT_TRUE(re.valid()) << printable(pattern);
  const std::vector<uint8_t> bytecode = re.compile();
  for (constants::MatchFlagType mode :
       {constants::matchDefault, constants::matchOnlyAtStart}) {
    for (const std::u16string &in : utf16Inputs) {
      const uint32_t len = in.size();
      for (uint32_t start = 0; start <= len; ++start) {
        std::string unfiltered = searchOutcome(
            bytecode,
            in.data(),
            len,
            start,
            mode | constants::matchNoStartFilter);
        if (unfiltered == "overflow")
          continue;
        EXPECT_EQ(
            unfiltered, searchOutcome(bytecode, in.data(), len, start, mode))
            << "/" << printable(pattern) << "/" << printable(flags) << " on \""
            << printable(in) << "\" from " << start << (mode ? " sticky" : "");
      }
    }
    for (const std::string &in : asciiInputs) {
      const uint32_t len = in.size();
      const constants::MatchFlagType asciiMode =
          mode | constants::matchInputAllAscii;
      for (uint32_t start = 0; start <= len; ++start) {
        std::string unfiltered = searchOutcome(
            bytecode,
            in.data(),
            len,
            start,
            asciiMode | constants::matchNoStartFilter);
        if (unfiltered == "overflow")
          continue;
        EXPECT_EQ(
            unfiltered,
            searchOutcome(bytecode, in.data(), len, start, asciiMode))
            << "/" << printable(pattern) << "/" << printable(flags)
            << " on ascii \"" << in << "\" from " << start
            << (mode ? " sticky" : "");
      }
    }
    for (const std::string &in : byteInputs) {
      const uint32_t len = in.size();
      for (uint32_t start = 0; start <= len; ++start) {
        std::string unfiltered = searchOutcome(
            bytecode,
            in.data(),
            len,
            start,
            mode | constants::matchNoStartFilter);
        if (unfiltered == "overflow")
          continue;
        EXPECT_EQ(
            unfiltered, searchOutcome(bytecode, in.data(), len, start, mode))
            << "/" << printable(pattern) << "/" << printable(flags)
            << " on bytes of \"" << printableBytes(in) << "\" from " << start
            << (mode ? " sticky" : "");
      }
    }
  }
}

TEST(Regex, StartFilterTransparent) {
  const std::pair<std::u16string, std::u16string> corpus[] = {
      {u"abc", u""},
      {u"a", u""},
      {u"a", u"i"},
      {u"a", u"iu"},
      {u"s", u"iu"},
      {u"k", u"iu"},
      {u"s", u"i"},
      {u"K", u"i"},
      {u"\\u017f", u"i"},
      {u"\\u017f", u"iu"},
      {u"\\u212a", u"iu"},
      {u"ab|cd", u""},
      {u"a|", u""},
      {u"x*y", u""},
      {u"x+y", u""},
      {u"^a", u""},
      {u"^b", u"m"},
      {u"a$", u"m"},
      {u"\\ba", u""},
      {u"\\bb", u"i"},
      {u"(?=b)a", u""},
      {u"(?<=a)b", u""},
      {u"(?!a)b", u""},
      {u"(?!a)\\w", u""},
      {u"(?<!a)\\w", u"u"},
      {u"\\1(a)", u""},
      {u"(?=(a))\\1", u""},
      {u"(a)\\1", u"i"},
      {u".", u""},
      {u".", u"s"},
      {u".", u"u"},
      {u".a", u"su"},
      {u"[a-c]", u""},
      {u"[^a]", u""},
      {u"[^a]", u"u"},
      {u"\\d", u""},
      {u"\\D", u""},
      {u"\\w", u""},
      {u"\\w", u"iu"},
      {u"\\W", u"iu"},
      {u"\\s", u""},
      {u"\\s+x", u""},
      {u"[\\s\\S]a", u""},
      {u"\\S", u""},
      {u"[a-z]", u"i"},
      {u"[a-z]", u"iu"},
      {u"[a\\u00e9]", u""},
      {u"[]", u""},
      {u"[^]", u""},
      {u"\\u{1F600}", u"u"},
      {u"[\\u{1F600}x]", u"u"},
      {u"\\uD83D", u"u"},
      {u"\\uDE00", u"u"},
      {u"\\uD83D", u""},
      // 32-bit operands whose low byte is ASCII ('a'), searched over bytes.
      {u"\\uD861", u"u"},
      {u"\\uD861", u"iu"},
      {u"\\u{1F461}", u"u"},
      {u"\\u{1F461}", u"iu"},
      {u"\\u2028|\\n", u""},
      {u"(?i:a)b", u""},
      {u"a(?i:b)", u""},
      {u"[\\s\u00e9]", u""},
      {u"[a\u00e9]x", u""},
      {u"a{0}b", u""},
      {u"a*?b", u""},
      {u"(a|)b", u""},
      {u"(?<=(a))\\1", u""},
      {u"(?<=(a))\\1b", u""},
#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
      {u"\\p{Lu}", u"u"},
      {u"\\P{Lu}", u"u"},
      {u"\\p{Lu}", u"iu"},
#endif
      {nestedGroups(63), u""},
      {nestedGroups(64), u""},
  };
  for (const auto &entry : corpus)
    expectStartFilterTransparent(entry.first, entry.second);
}

/// The char executor must not truncate a 32-bit pattern code point to its
/// low byte: a byte can never equal U+D861 or U+1F461, whose low byte is
/// 'a'.
TEST(Regex, CharPathDoesNotTruncateCodePoints) {
  static const char16_t *const patterns[][2] = {
      {u"\\uD861", u"u"},
      {u"\\uD861", u"iu"},
      {u"\\u{1F461}", u"u"},
      {u"\\u{1F461}", u"iu"},
  };
  static const std::string inputs[] = {
      "a",
      "\xC3\xA9"
      "a",
      "xa\x80"
      "a\xff",
      "\xe2\x80\xa8"
      "a",
  };
  for (const auto &p : patterns) {
    cregex re(p[0], p[1]);
    ASSERT_TRUE(re.valid()) << printable(p[0]) << "/" << printable(p[1]);
    const std::vector<uint8_t> bytecode = re.compile();
    for (const std::string &in : inputs) {
      for (constants::MatchFlagType mode :
           {constants::matchDefault,
            constants::matchDefault | constants::matchNoStartFilter}) {
        EXPECT_EQ(
            "nomatch", searchOutcome(bytecode, in.data(), in.size(), 0, mode))
            << "/" << printable(p[0]) << "/" << printable(p[1])
            << " on bytes of \"" << printableBytes(in) << "\"";
      }
    }
  }
}

TEST(Regex, StartFilterAvoidsOverflow) {
  // Unfiltered, position 0 enters the loop and overflows the
  // backtrack stack before testing 'a'; filtered, no position is tried. It
  // runs once each way: an unfiltered run builds 2^24 backtrack records.
  // The required-literal prefilter (literal "a") is off in both runs, so
  // only the start filter decides.
  const std::vector<uint8_t> bytecode = cregex(u"(){999999999}a").compile();
  const char16_t text[] = u"b";
  cmatch m;
  EXPECT_EQ(
      MatchRuntimeResult::StackOverflow,
      searchWithBytecode(
          bytecode,
          text,
          0,
          1,
          &m,
          constants::matchNoStartFilter | constants::matchNoRequiredLiteral));
  EXPECT_EQ(
      MatchRuntimeResult::NoMatch,
      searchWithBytecode(
          bytecode, text, 0, 1, &m, constants::matchNoRequiredLiteral));
}

/// \return the header of the regex \p pattern with \p flags, after checking
/// that its required-literal fields are consistent: requiredRareIndex is
/// inside the literal (0 when there is none) and the unused bytes of
/// required are zero.
RegexBytecodeHeader requiredHeaderOf(
    const std::u16string &pattern,
    const char16_t *flags = u"") {
  RegexBytecodeHeader header{};
  cregex re(pattern.c_str(), flags);
  EXPECT_TRUE(re.valid()) << printable(pattern);
  if (!re.valid())
    return header;
  const std::vector<uint8_t> bytecode = re.compile();
  EXPECT_GE(bytecode.size(), sizeof(header));
  std::memcpy(&header, bytecode.data(), sizeof(header));
  EXPECT_LE(header.requiredLength, sizeof(header.required));
  if (header.requiredLength == 0)
    EXPECT_EQ(0u, header.requiredRareIndex);
  else
    EXPECT_LT(header.requiredRareIndex, header.requiredLength);
  for (size_t i = header.requiredLength; i < sizeof(header.required); ++i)
    EXPECT_EQ(0, header.required[i]) << printable(pattern);
  return header;
}

/// \return the required literal of the regex \p pattern with \p flags, empty
/// if it has none.
std::string requiredLiteralOf(
    const std::u16string &pattern,
    const char16_t *flags = u"") {
  RegexBytecodeHeader header = requiredHeaderOf(pattern, flags);
  return std::string(header.required, header.requiredLength);
}

TEST(Regex, RequiredLiteralHeader) {
  // re17 of Octane RegExp: the run "\/Qngr( is the longest; the group
  // before it and the one after it end the runs, and )\/" has 4 units.
  EXPECT_EQ(
      "\"\\/Qngr(",
      requiredLiteralOf(
          uR"re((^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\")re", u"g"));

  // A capture group whose contents are all Exact extends the run.
  EXPECT_EQ("abcd", requiredLiteralOf(u"a(bc)d"));

  // A loop with min >= 1 contributes its body's literal, and ends the run.
  EXPECT_EQ("abc", requiredLiteralOf(u"x(?:abc)+y"));
  // A loop with min == 0 contributes nothing.
  EXPECT_EQ("c", requiredLiteralOf(u"(?:ab)*c"));
  EXPECT_EQ("", requiredLiteralOf(u"x*"));

  // An alternation contributes only a literal common to every alternative.
  EXPECT_EQ("", requiredLiteralOf(u"abc|abd"));
  EXPECT_EQ("foo", requiredLiteralOf(u"(?:foo|foo)xy"));

  // Case-insensitive: the global flag, a node-local flag, and a global flag
  // with a case-sensitive group.
  EXPECT_EQ("", requiredLiteralOf(u"abc", u"i"));
  EXPECT_EQ("", requiredLiteralOf(u"(?i:abc)"));
  EXPECT_EQ("", requiredLiteralOf(u"(?-i:abc)", u"i"));

  // Lookarounds are zero-width and are not descended into.
  EXPECT_EQ("x", requiredLiteralOf(u"(?<=abcd)x"));
  EXPECT_EQ("x", requiredLiteralOf(u"(?=abcd)x"));

  // A back-reference ends the run.
  EXPECT_EQ("bcd", requiredLiteralOf(u"(a)\\1bcd"));
  // A zero-width assertion neither ends nor extends the run.
  EXPECT_EQ("abc", requiredLiteralOf(u"a\\bbc"));
  // A non-ASCII character ends the run: runs abc and de.
  EXPECT_EQ("abc", requiredLiteralOf(u"abc\\u00e9de"));

  // A single-unit bracket extends the run; a wider one ends it.
  EXPECT_EQ("abc", requiredLiteralOf(u"[a]bc"));
  EXPECT_EQ("cd", requiredLiteralOf(u"[ab]cd"));
  // Each guard of the single-unit rule: negated, a class, a non-ASCII
  // member (the pattern holds U+00E9 itself), case-insensitive.
  EXPECT_EQ("bc", requiredLiteralOf(u"[^a]bc"));
  EXPECT_EQ("bc", requiredLiteralOf(u"[\\da]bc"));
  EXPECT_EQ("bc", requiredLiteralOf(u"[\u00e9]bc"));
  EXPECT_EQ("bc", requiredLiteralOf(u"(?i:[a])bc"));

  // /v class strings: a class with strings and single characters is an
  // alternation of a StringSetNode and a bracket, whose best literals ("" and
  // "d") differ; a class with one string is a StringSetNode. Neither yields
  // a literal, so the run after them is the literal.
  EXPECT_EQ("xy", requiredLiteralOf(u"[\\q{abc}d]xy", u"v"));
  EXPECT_EQ("x", requiredLiteralOf(u"[\\q{abcd}]x", u"v"));

  // Equal lengths: the rarer rarest unit wins (uppercase is rarer than
  // lowercase).
  EXPECT_EQ("XY", requiredLiteralOf(u"ab.XY"));

  // A 20-unit literal keeps the 16-unit window that puts its rarest unit,
  // K at index 10, at index 8: units [2, 18).
  RegexBytecodeHeader header = requiredHeaderOf(u"abcdefghijKlmnopqrst");
  EXPECT_EQ(
      "cdefghijKlmnopqr", std::string(header.required, header.requiredLength));
  EXPECT_EQ(8u, header.requiredRareIndex);
  // The window stops at the ends of the literal.
  header = requiredHeaderOf(u"Kabcdefghijklmnopqrs");
  EXPECT_EQ(
      "Kabcdefghijklmno", std::string(header.required, header.requiredLength));
  EXPECT_EQ(0u, header.requiredRareIndex);
  header = requiredHeaderOf(u"abcdefghijklmnopqrsK");
  EXPECT_EQ(
      "efghijklmnopqrsK", std::string(header.required, header.requiredLength));
  EXPECT_EQ(15u, header.requiredRareIndex);

  // The depth cap: the innermost list of N nested groups is at depth N.
  EXPECT_EQ("a", requiredLiteralOf(nestedGroups(63)));
  EXPECT_EQ("", requiredLiteralOf(nestedGroups(64)));
}

/// Check that the required-literal prefilter of \p pattern with \p flags
/// never changes a search result: over UTF-16, ASCII and other byte inputs,
/// at every start index, with and without matchOnlyAtStart (sticky), the
/// search with the prefilter and the one without (matchNoRequiredLiteral)
/// give the same outcome, unless the one without overflows: a search the
/// prefilter rejects never runs the matcher.
void expectRequiredLiteralTransparent(
    const std::u16string &pattern,
    const std::u16string &flags) {
  // The literals of the corpus below at the very start, in the middle, only
  // at the very end, only in part, inside a match and overlapping a failed
  // attempt; every start index also puts them before the start. \x escapes
  // are split so no hex digit follows them.
  static const std::u16string utf16Inputs[] = {
      u"",
      u"abc",
      u"zzabc",
      u"abcd",
      u"aabcabd",
      u"xabcabcy",
      u"abcxabcy",
      u"cabc",
      u"abbbc",
      u"xabcd",
      u"yabcd",
      u"abc\nabc",
      u"\"abc\"",
      u"q\"abc\"",
      u"abcde",
      u"abcéde",
      u"éabcédeé",
      u"xfooxyfoo",
      u"fooxy",
      u"abcdx",
      u"abcxy",
      u"zdxy xy",
      u"(a)abcd aabcd",
      u"a bc abc",
      u"ABCx abcx",
      u"\xD83D\xDE00"
      u"abc"
      u"\xD83D\xDE00",
      u"x\"\\/Qngr(12)\\/\"",
      u"\"\\/Qngr(12)\\/\"",
      u"\\\"\\/Qngr(12)\\/\"",
      u"\"\\/Qngr(",
      u"\"\\/Qngr(\"\\/Qngr(7)\\/\"",
      u"\"\\/Qngr(é",
      u"zabcdefghijKlmnopqrstz",
      u"cdefghijKlmnopqr",
      u"abcdefghijKlmnopqrs",
  };
  // Units >= 0x80 on the char path, searched without matchInputAllAscii,
  // like the UTF-8 text the dependency extractor passes.
  static const std::string byteInputs[] = {
      "\xe9"
      "abc\xff",
      "x\"\\/Qngr(1)\\/\"\x80",
      "ab\xc3\xa9"
      "de abc",
      "\xc3\xa9"
      "abc\xc3\xa9"
      "de",
  };
  cregex re(pattern.c_str(), flags.c_str());
  ASSERT_TRUE(re.valid()) << printable(pattern);
  const std::vector<uint8_t> bytecode = re.compile();
  // Compare the search of text[0, len) from start with and without the
  // prefilter, under mode; desc describes the input.
  auto check = [&](const auto *text,
                   uint32_t len,
                   constants::MatchFlagType mode,
                   const std::string &desc) {
    for (uint32_t start = 0; start <= len; ++start) {
      std::string baseline = searchOutcome(
          bytecode, text, len, start, mode | constants::matchNoRequiredLiteral);
      if (baseline == "overflow")
        continue;
      EXPECT_EQ(baseline, searchOutcome(bytecode, text, len, start, mode))
          << "/" << printable(pattern) << "/" << printable(flags) << " on "
          << desc << " from " << start
          << ((mode & constants::matchOnlyAtStart) ? " sticky" : "");
    }
  };
  for (constants::MatchFlagType mode :
       {constants::matchDefault, constants::matchOnlyAtStart}) {
    for (const std::u16string &in : utf16Inputs) {
      check(in.data(), in.size(), mode, "\"" + printable(in) + "\"");
      // The all-ASCII inputs again on the char path.
      if (std::all_of(
              in.begin(), in.end(), [](char16_t c) { return c < 0x80; })) {
        const std::string ascii(in.begin(), in.end());
        check(
            ascii.data(),
            ascii.size(),
            mode | constants::matchInputAllAscii,
            "ascii \"" + ascii + "\"");
      }
    }
    for (const std::string &in : byteInputs)
      check(
          in.data(),
          in.size(),
          mode,
          "bytes of \"" + printableBytes(in) + "\"");
  }
}

TEST(Regex, RequiredLiteralTransparent) {
  const std::pair<std::u16string, std::u16string> corpus[] = {
      {uR"re((^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\")re", u"g"},
      {u"abc", u""},
      {u"a(bc)d", u""},
      {u"x(?:abc)+y", u""},
      {u"(?:ab)*c", u""},
      {u"(?:foo|foo)xy", u""},
      {u"(?<=abcd)x", u""},
      {u"(?=abcd)x", u""},
      {u"(a)\\1bcd", u""},
      {u"a\\bbc", u""},
      {u"abc\\u00e9de", u""},
      {u"abc\\u00e9de", u"u"},
      {u"abcdefghijKlmnopqrst", u""},
      {u"[a]bc", u""},
      {u"[ab]cd", u""},
      {u"ab.XY", u""},
      {u"ab+c", u""},
      {u"(?:x|y)abc", u""},
      {u"abc$", u""},
      {u"abc$", u"m"},
      {u"^abc", u""},
      {u"^abc", u"m"},
      {u"(?<=a)bc", u""},
      {u"bc(?=d)", u""},
      {u"[^\"]*\"abc\"", u""},
      {u"(?i:abc)x", u""},
      {u"(?-i:abc)", u"iu"},
      {u"abc", u"u"},
      {u"\\u{1F600}abc", u"u"},
      {u"[\\q{abc}d]xy", u"v"},
      {u"[\\q{abcd}]x", u"v"},
  };
  for (const auto &entry : corpus)
    expectRequiredLiteralTransparent(entry.first, entry.second);
}

TEST(Regex, DuplicateNamedGroups) {
  using namespace constants;
  // A capture group name may be reused only when some enclosing disjunction
  // puts the two groups in different alternatives, so that they can never both
  // participate in a match (ES2025 duplicate named capturing groups).
  EXPECT_EQ(error_for(u"(?<a>x)|(?<a>y)"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?<a>x)|(?<a>y)|(?<a>z)"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?:(?<a>x)|(?<a>y))|(?<a>z)"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?:(?:(?<a>1)|(?<a>2))|(?<a>3))"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?:(?<a>x)|(?<a>y))(?<b>z)"), ErrorType::None);
  // Quantifying the disjunction does not let both groups participate at once.
  EXPECT_EQ(error_for(u"(?:(?<a>1)|(?<a>2))+"), ErrorType::None);
  // A group can be separated by a disjunction at any enclosing depth.
  EXPECT_EQ(error_for(u"(?:(?<a>1)(?:q))|(?<a>2)"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?<a>x)|(?:(?:(?<a>y)))"), ErrorType::None);
  // Modifier groups and lookarounds delimit disjunctions too.
  EXPECT_EQ(error_for(u"(?i:(?<a>x))|(?<a>y)"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?=(?<a>x))|(?<a>y)"), ErrorType::None);

  EXPECT_EQ(error_for(u"(?<a>x)(?<a>y)"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?<a>x)(?:(?<a>y))"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?:(?<a>x))(?<a>y)"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?:(?<a>x)|(?<a>y))(?<a>z)"),
      ErrorType::DuplicateCaptureGroupName);
  // Mutual exclusion is not transitive: a and b are separated from c, but not
  // from each other.
  EXPECT_EQ(
      error_for(u"(?<a>1)(?<a>2)|(?<a>3)"),
      ErrorType::DuplicateCaptureGroupName);
  // Lookarounds are not special; the rule is purely syntactic.
  EXPECT_EQ(
      error_for(u"(?=(?<a>x))(?<a>y)"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?!(?<a>x))(?<a>y)"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?<=(?<a>x))(?<a>y)"), ErrorType::DuplicateCaptureGroupName);
  // Two sibling disjunctions inside one alternative separate nothing.
  EXPECT_EQ(
      error_for(u"(a|(?<n>b))((?<n>c)|d)"),
      ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(
      error_for(u"(?:(?<a>1)|(?<a>2))(?:(?<a>3)|(?<a>4))"),
      ErrorType::DuplicateCaptureGroupName);

  // A named backreference refers to every group with that name, so it is only
  // an error when no group defines the name at all.
  EXPECT_EQ(error_for(u"(?:(?<a>x)|(?<a>y))\\k<a>"), ErrorType::None);
  EXPECT_EQ(
      error_for(u"(?:(?<a>x)|(?<a>y))\\k<b>"),
      ErrorType::NonexistentNamedCaptureReference);
  // The name may be defined after the reference, in either alternative.
  EXPECT_EQ(error_for(u"\\k<a>(?:(?<a>x)|(?<a>y))"), ErrorType::None);
  EXPECT_EQ(error_for(u"(?:\\k<a>|(?<a>y))"), ErrorType::None);

  // Many mutually exclusive groups may share one name. Validating this must
  // not degenerate into comparing every use of the name against every other.
  {
    std::u16string manyAlternatives;
    for (int i = 0; i < 20000; i++) {
      if (i)
        manyAlternatives += u'|';
      manyAlternatives += u"(?<a>x)";
    }
    EXPECT_EQ(error_for(manyAlternatives.c_str()), ErrorType::None);
    // The same groups in sequence rather than in alternation are a conflict.
    EXPECT_EQ(
        error_for((manyAlternatives + u"(?<a>x)").c_str()),
        ErrorType::DuplicateCaptureGroupName);
  }

  // All of the above also holds with the unicode flag, which skips the
  // reparsing that a non-unicode pattern needs to resolve \k.
  EXPECT_EQ(error_for(u"(?<a>x)|(?<a>y)", u"u"), ErrorType::None);
  EXPECT_EQ(
      error_for(u"(?<a>x)(?<a>y)", u"u"), ErrorType::DuplicateCaptureGroupName);
  EXPECT_EQ(error_for(u"\\k<a>(?:(?<a>x)|(?<a>y))", u"u"), ErrorType::None);
}

TEST(Regex, DuplicateNamedGroupsBackRef) {
  cmatch matchRanges;
  // A backreference to a duplicated name matches whichever group participated.
  cregex re(u"^(?:(?<a>x)|(?<a>y))\\k<a>$");
  EXPECT_TRUE(search(u"xx", matchRanges, re));
  EXPECT_TRUE(search(u"yy", matchRanges, re));
  EXPECT_FALSE(search(u"xy", matchRanges, re));
  EXPECT_FALSE(search(u"yx", matchRanges, re));

  // When no group with the name participated, the backreference matches empty.
  cregex none(u"^(?:z|(?<a>x)|(?<a>y))\\k<a>$");
  EXPECT_TRUE(search(u"z", matchRanges, none));

  // Case-insensitive comparison still applies.
  cregex icase(u"^(?:(?<a>x)|(?<a>y))\\k<a>$", u"i");
  EXPECT_TRUE(search(u"xX", matchRanges, icase));
  EXPECT_FALSE(search(u"xY", matchRanges, icase));

  // Only the group that participated is captured; the other stays unmatched.
  cregex groups(u"^(?:(?<a>x)|(?<a>y))$");
  ASSERT_TRUE(search(u"y", matchRanges, groups));
  EXPECT_EQ("(0-1) nm (0-1)", flatten(matchRanges));
}

TEST(Regex, NamedGroupU10000Escape) {
  for (const char16_t *pattern :
       {u"(?<\\u{10000}>a)", u"(?<\\uD800\\uDC00>a)", u"(?<\U00010000>a)"}) {
    cregex re(pattern);
    ASSERT_TRUE(re.valid());
    ASSERT_EQ(re.getOrderedNamedGroups().size(), 1u);
    const auto &name = re.getOrderedNamedGroups().front();
    ASSERT_EQ(name.size(), 2u);
    EXPECT_EQ(name[0], 0xD800);
    EXPECT_EQ(name[1], 0xDC00);
  }

  cregex backref(u"^(?<\U00010000>a)\\k<\\u{10000}>$");
  ASSERT_TRUE(backref.valid());
  cmatch matchRanges;
  EXPECT_TRUE(search(u"aa", matchRanges, backref));
  EXPECT_FALSE(search(u"ab", matchRanges, backref));

  EXPECT_EQ(
      error_for(u"(?<\U00010000>a)(?<\\u{10000}>b)"),
      constants::ErrorType::DuplicateCaptureGroupName);
}

} // end anonymous namespace
