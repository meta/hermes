/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Platform/Unicode/CharacterProperties.h"
#include "hermes/Platform/Unicode/CodePointSet.h"
#include "hermes/Platform/Unicode/PlatformUnicode.h"
#include "hermes/Regex/RegexTraits.h"

#include "gtest/gtest.h"

#include <array>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES
namespace hermes {
#include "UnicodeData.inc"
} // namespace hermes
#endif

using namespace hermes;

namespace {

// This might look like a silly test, but it should be useful if we
// need to add tricky optimizations to isUnicodeOnlySpace
TEST(UnicodeTest, isUnicodeOnlySpace) {
  for (uint32_t i = 1; i < 128; i++) {
    EXPECT_FALSE(hermes::isUnicodeOnlySpace(i))
        << "No ASCII character is a unicode-only space. (code: " << i << ")";
  }

  std::vector<uint32_t> unicode_space_cps{
      0x1680,
      0x2000,
      0x2001,
      0x2002,
      0x2003,
      0x2004,
      0x2005,
      0x2006,
      0x2007,
      0x2008,
      0x2009,
      0x200A,
      0x202F,
      0x205F,
      0x3000};

  for (auto cp : unicode_space_cps) {
    EXPECT_TRUE(hermes::isUnicodeOnlySpace(cp))
        << "Code point " << cp << " is a unicode-only space.";
  }

  // Test for off-by-one errors.
  std::vector<uint32_t> unicode_non_space_cps{
      0x167f,
      0x1681,
      0x1fff,
      0x200B,
      0x202E,
      0x2030,
      0x205E,
      0x2060,
      0x2fff,
      0x3001};

  for (auto cp : unicode_non_space_cps) {
    EXPECT_FALSE(hermes::isUnicodeOnlySpace(cp))
        << "Code point " << cp << " is not a unicode-only space.";
  }
}

// Verify some correct canonicalizations.
TEST(UnicodeTest, LegacyU16Canonicalization) {
  regex::UTF16RegexTraits traits;
  auto canon = [&traits](char16_t c) {
    return traits.canonicalize(c, false /* not unicode */);
  };
  EXPECT_EQ('A', canon('a'));
  EXPECT_EQ('/', canon('/'));
  EXPECT_EQ(0x053D, canon(0x053D)); // "ARMENIAN CAPITAL LETTER XEH"
  EXPECT_EQ(0x053D, canon(0x056D)); // "ARMENIAN SMALL LETTER XEH"
  EXPECT_EQ(0xA78D, canon(0x0265)); // "LATIN CAPITAL LETTER TURNED H"
  EXPECT_EQ(0x042A,
            canon(0x042A)); // "CYRILLIC CAPITAL LETTER HARD SIGN"
  EXPECT_EQ(0x042A, canon(0x1C86)); // "CYRILLIC SMALL LETTER TALL HARD SIGN"
  EXPECT_EQ(0x042A, canon(0x044A)); // "CYRILLIC SMALL LETTER HARD SIGN"
  EXPECT_EQ(0x0422, canon(0x1C85)); // "CYRILLIC CAPITAL LETTER TE"
  EXPECT_EQ(0x0422, canon(0x1C84)); // "CYRILLIC CAPITAL LETTER TE"
  EXPECT_EQ(0x0422, canon(0x0442)); // "CYRILLIC SMALL LETTER TE"
  EXPECT_EQ(0x01CA, canon(0x01CA)); // "LATIN CAPITAL LETTER NJ"
  EXPECT_EQ(
      0x01CA,
      canon(0x01CB)); // "LATIN CAPITAL LETTER N WITH SMALL LETTER J"
  EXPECT_EQ(0x01CA, canon(0x01CC)); // "LATIN SMALL LETTER NJ"
  EXPECT_EQ(0x212B, canon(0x212B)); // "ANGSTROM SIGN"
}

TEST(UnicodeTest, ASCIICanonicalization) {
  regex::ASCIIRegexTraits traits;
  for (int c = 0; c <= 127; c++) {
    EXPECT_EQ(
        toupper(c), traits.canonicalize((char)c, false /* not Unicode */));
    EXPECT_EQ(tolower(c), traits.canonicalize((char)c, true /* Unicode */));
  }
}

static std::string flatten(const CodePointSet &cps) {
  std::string result;
  for (const auto &range : cps.ranges()) {
    EXPECT_GT(range.length, 0u);
    if (!result.empty())
      result += ", ";
    result += std::to_string(range.first);
    result += '-';
    result += std::to_string(range.end() - 1);
  }
  return result;
}

TEST(UnicodeTest, CodePointSet) {
  EXPECT_EQ(flatten(CodePointSet{}), flatten(CodePointSet{}));

  CodePointSet cps;
  cps.add(10);
  EXPECT_EQ("10-10", flatten(cps));
  cps.add(5);
  EXPECT_EQ("5-5, 10-10", flatten(cps));

  cps.add(CodePointRange{2, 2});
  EXPECT_EQ("2-3, 5-5, 10-10", flatten(cps));

  cps.add(CodePointRange{3, 4});
  EXPECT_EQ("2-6, 10-10", flatten(cps));

  cps.add(CodePointRange{100, 1});
  EXPECT_EQ("2-6, 10-10, 100-100", flatten(cps));

  cps.add(CodePointRange{101, 1});
  EXPECT_EQ("2-6, 10-10, 100-101", flatten(cps));

  cps.add(CodePointRange{0, 1001});
  EXPECT_EQ("0-1000", flatten(cps));
}

#ifdef HERMES_ENABLE_UNICODE_REGEXP_PROPERTY_ESCAPES

static CodePointSet propertySet(
    std::string_view name,
    std::string_view value = "",
    bool inverted = false) {
  CodePointSet result;
  addRangeArrayPoolToBracket(
      &result, unicodePropertyRanges(name, value), inverted);
  return result;
}

TEST(UnicodeTest, PropertyRangeBoundaries) {
  EXPECT_EQ("0-127", flatten(propertySet("ASCII")));
  EXPECT_EQ("0-1114111", flatten(propertySet("Any")));
  auto letters = propertySet("L");
  EXPECT_TRUE(letters.contains('A'));
  EXPECT_FALSE(letters.contains('0'));
  EXPECT_TRUE(letters.contains(0x10400));
  EXPECT_FALSE(letters.contains(UNICODE_MAX_VALUE));
}

TEST(UnicodeTest, InvertedPropertyRangeBoundaries) {
  auto inverted = propertySet("ASCII", "", true);
  EXPECT_FALSE(inverted.contains(0));
  EXPECT_FALSE(inverted.contains(127));
  EXPECT_TRUE(inverted.contains(128));
  EXPECT_TRUE(inverted.contains(0x10400));
  EXPECT_TRUE(inverted.contains(UNICODE_MAX_VALUE));
}

TEST(UnicodeTest, CompoundPropertyRangeResets) {
  CodePointSet letters;
  for (auto category : {"Ll", "Lt", "Lu", "Lm", "Lo"}) {
    addRangeArrayPoolToBracket(
        &letters, unicodePropertyRanges(category, ""), false);
  }
  EXPECT_EQ(flatten(letters), flatten(propertySet("L")));
  EXPECT_EQ(flatten(propertySet("Cn")), flatten(propertySet("Script", "Zzzz")));
}

TEST(UnicodeTest, ScriptExtensionRangeResets) {
  EXPECT_FALSE(propertySet("Script", "Hira").contains(0x30A0));
  auto hiragana = propertySet("Script_Extensions", "Hira");
  EXPECT_TRUE(hiragana.contains(0x30A0));
  EXPECT_TRUE(hiragana.contains(0x3042));
  EXPECT_FALSE(hiragana.contains('A'));

  auto latin = propertySet("Script_Extensions", "Latin");
  auto inverted = propertySet("Script_Extensions", "Latin", true);
  EXPECT_TRUE(latin.contains(0x202F));
  EXPECT_FALSE(inverted.contains(0x202F));
  EXPECT_TRUE(latin.contains('A'));
  EXPECT_FALSE(inverted.contains('A'));
  EXPECT_FALSE(latin.contains(0x4F60));
  EXPECT_TRUE(inverted.contains(0x4F60));
  EXPECT_TRUE(inverted.contains(UNICODE_MAX_VALUE));
}

TEST(UnicodeTest, PropertyRangeReferenceEndsInsideRun) {
  const auto uppercase = unicodePropertyRanges("Lu", "");
  ASSERT_EQ(1u, uppercase.size());
  auto prefix = uppercase.front();

  // The block starts with a reset and four ranges (ten bytes in total).
  // Its first run starts at U+0102. Consume just that first singleton.
  ASSERT_LT(prefix.offset + 11u, sizeof(UNICODE_RANGE_POOL));
  ASSERT_EQ(0x7F, UNICODE_RANGE_POOL[prefix.offset + 10]);
  ASSERT_GT(UNICODE_RANGE_POOL[prefix.offset + 11], 1u);
  prefix.size = 5;

  CodePointSet result;
  addRangeArrayPoolToBracket(&result, {&prefix, 1}, false);
  EXPECT_EQ("65-90, 192-214, 216-222, 256-256, 258-258", flatten(result));
}

#endif

/// Build a CodePointSet from a list of inclusive [first, last] pairs.
static CodePointSet makeSet(
    std::initializer_list<std::pair<uint32_t, uint32_t>> ranges) {
  CodePointSet result;
  for (const auto &r : ranges)
    result.add(CodePointRange{r.first, r.second - r.first + 1});
  return result;
}

TEST(UnicodeTest, CodePointSetIntersect) {
  auto intersect = [](CodePointSet a, const CodePointSet &b) {
    a.intersectWith(b);
    return flatten(a);
  };
  // Empty and disjoint sets.
  EXPECT_EQ("", intersect({}, {}));
  EXPECT_EQ("", intersect(makeSet({{1, 5}}), {}));
  EXPECT_EQ("", intersect({}, makeSet({{1, 5}})));
  EXPECT_EQ("", intersect(makeSet({{1, 5}}), makeSet({{6, 10}})));
  EXPECT_EQ("", intersect(makeSet({{6, 10}}), makeSet({{1, 5}})));
  // Identical, nested, and partially overlapping ranges.
  EXPECT_EQ("1-5", intersect(makeSet({{1, 5}}), makeSet({{1, 5}})));
  EXPECT_EQ("2-4", intersect(makeSet({{1, 5}}), makeSet({{2, 4}})));
  EXPECT_EQ("2-4", intersect(makeSet({{2, 4}}), makeSet({{1, 5}})));
  EXPECT_EQ("3-5", intersect(makeSet({{1, 5}}), makeSet({{3, 8}})));
  EXPECT_EQ("3-5", intersect(makeSet({{3, 8}}), makeSet({{1, 5}})));
  EXPECT_EQ("5-5", intersect(makeSet({{1, 5}}), makeSet({{5, 8}})));
  // One range of the left set overlapping several of the right, and vice
  // versa.
  EXPECT_EQ(
      "2-3, 5-6, 8-9",
      intersect(makeSet({{0, 10}}), makeSet({{2, 3}, {5, 6}, {8, 9}})));
  EXPECT_EQ(
      "2-3, 5-6, 8-9",
      intersect(makeSet({{2, 3}, {5, 6}, {8, 9}}), makeSet({{0, 10}})));
  EXPECT_EQ(
      "3-3, 6-6, 8-8, 10-12",
      intersect(
          makeSet({{0, 3}, {6, 8}, {10, 20}}),
          makeSet({{3, 6}, {8, 12}, {30, 40}})));
  // Self intersection is the identity.
  CodePointSet self = makeSet({{1, 2}, {4, 4}, {100, 200}});
  self.intersectWith(self);
  EXPECT_EQ("1-2, 4-4, 100-200", flatten(self));
}

TEST(UnicodeTest, CodePointSetSubtract) {
  auto subtract = [](CodePointSet a, const CodePointSet &b) {
    a.subtract(b);
    return flatten(a);
  };
  EXPECT_EQ("", subtract({}, {}));
  EXPECT_EQ("", subtract({}, makeSet({{1, 5}})));
  EXPECT_EQ("1-5", subtract(makeSet({{1, 5}}), {}));
  EXPECT_EQ("1-5", subtract(makeSet({{1, 5}}), makeSet({{6, 10}})));
  EXPECT_EQ("", subtract(makeSet({{1, 5}}), makeSet({{1, 5}})));
  EXPECT_EQ("", subtract(makeSet({{2, 4}}), makeSet({{1, 5}})));
  EXPECT_EQ("1-1, 5-5", subtract(makeSet({{1, 5}}), makeSet({{2, 4}})));
  EXPECT_EQ("1-2", subtract(makeSet({{1, 5}}), makeSet({{3, 8}})));
  EXPECT_EQ("6-8", subtract(makeSet({{3, 8}}), makeSet({{1, 5}})));
  EXPECT_EQ(
      "0-1, 4-4, 7-7, 10-10",
      subtract(makeSet({{0, 10}}), makeSet({{2, 3}, {5, 6}, {8, 9}})));
  EXPECT_EQ(
      "0-2, 7-7, 13-20",
      subtract(
          makeSet({{0, 3}, {6, 8}, {10, 20}}),
          makeSet({{3, 6}, {8, 12}, {30, 40}})));
  // Subtracting a set that extends beyond the maximum code point of the
  // left set.
  EXPECT_EQ("0-4", subtract(makeSet({{0, 10}}), makeSet({{5, 0x10FFFF}})));
  EXPECT_EQ(
      "0-0, 1114111-1114111",
      subtract(makeSet({{0, 0x10FFFF}}), makeSet({{1, 0x10FFFE}})));
}

TEST(UnicodeTest, AddLegacyCanonicalEquivalentCharacters) {
  auto flattenCanonically = [](const CodePointSet &cps) {
    return flatten(makeCanonicallyEquivalent(cps, false /* not unicode */));
  };

  CodePointSet cps;
  cps.add('&');
  EXPECT_EQ("38-38", flattenCanonically(cps));
  cps.add('A');
  EXPECT_EQ("38-38, 65-65, 97-97", flattenCanonically(cps));
  cps.add(CodePointRange{'A', 'Z' - 'A' + 1});
  EXPECT_EQ("38-38, 65-90, 97-122", flattenCanonically(cps));
  cps.add(0x01DF); // 479
  cps.add(0x01E3); // 483
  cps.add(0x01E6); // 486
  EXPECT_EQ(
      "38-38, 65-90, 97-122, 478-479, 482-483, 486-487",
      flattenCanonically(cps));
}

TEST(UnicodeTest, AddUnicodeCanonicalEquivalentCharacters) {
  auto flattenCanonically = [](const CodePointSet &cps) {
    return flatten(makeCanonicallyEquivalent(cps, true /* unicode */));
  };

  CodePointSet cps;
  cps.add('&');
  EXPECT_EQ("38-38", flattenCanonically(cps));
  cps.add('A');
  EXPECT_EQ("38-38, 65-65, 97-97", flattenCanonically(cps));
  cps.add(CodePointRange{'A', 'Z' - 'A' + 1});
  EXPECT_EQ(
      "38-38, 65-90, 97-122, 383-383, 8490-8490", flattenCanonically(cps));
  cps.add(0x01DF); // 479
  cps.add(0x01E3); // 483
  cps.add(0x01E6); // 486
  EXPECT_EQ(
      "38-38, 65-90, 97-122, 383-383, 478-479, 482-483, 486-487, 8490-8490",
      flattenCanonically(cps));
}

} // end anonymous namespace
