/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/StringPrimitive.h"
#include "hermes/VM/StringView.h"

#include "llvh/Support/AlignOf.h"

#include "VMRuntimeTestHelpers.h"

#include <climits>
#include <iterator>
#include <random>
#include <string>
#include <utility>

#include "gtest/gtest.h"

using namespace hermes::vm;

namespace {

using StringPrimTest = RuntimeTestFixture;

TEST_F(StringPrimTest, CreateTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str1;
    PinnedValue<StringPrimitive> str2;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  auto str1 = createNoThrowForTest(runtime, "hello", lv.str1);
  auto str2 = createNoThrowForTest(runtime, "foo", lv.str2);

  EXPECT_EQ(5u, str1->getStringLength());
  EXPECT_TRUE(
      StringPrimitive::createStringView(runtime, str1)
          .equals(createUTF16Ref(u"hello")));

  EXPECT_EQ(3u, str2->getStringLength());
  EXPECT_TRUE(
      StringPrimitive::createStringView(runtime, str2)
          .equals(createUTF16Ref(u"foo")));
}

TEST_F(StringPrimTest, EqualityTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> s1;
    PinnedValue<StringPrimitive> s2;
    PinnedValue<StringPrimitive> s3;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  auto s1 = createNoThrowForTest(runtime, createUTF16Ref(u"abc"), lv.s1);
  auto s2 = createNoThrowForTest(runtime, createUTF16Ref(u"abc"), lv.s2);
  auto s3 = createNoThrowForTest(runtime, createUTF16Ref(u"abcdef"), lv.s3);
  EXPECT_TRUE(s1->equals(s2.get()));
  EXPECT_FALSE(s1->equals(s3.get()));
}

TEST_F(StringPrimTest, CreateASCIITest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> s1;
    PinnedValue<StringPrimitive> s2;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  auto s1 = createNoThrowForTest(runtime, createUTF16Ref(u"hello"), lv.s1);
  auto s2 = createNoThrowForTest(runtime, "hello", lv.s2);
  EXPECT_TRUE(s1->equals(s2.get()));
}

TEST_F(StringPrimTest, CreateEfficientTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> s1;
    PinnedValue<StringPrimitive> s2;
    PinnedValue<StringPrimitive> s3;
    PinnedValue<StringPrimitive> s4;
    PinnedValue<StringPrimitive> e1;
    PinnedValue<StringPrimitive> e2;
    PinnedValue<StringPrimitive> e3;
    PinnedValue<StringPrimitive> e4;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto handlefy = [&](CallResult<HermesValue> cr,
                      PinnedValue<StringPrimitive> &slot) {
    slot.castAndSetHermesValue<StringPrimitive>(*cr);
    return Handle<StringPrimitive>(slot);
  };

  static_assert(
      StringPrimitive::EXTERNAL_STRING_MIN_SIZE > 3,
      "Test strings should be shorter than EXTERNAL_STRING_MIN_SIZE");
  std::string narrowShort = "foo";
  std::u16string wideShort(u"foo");
  auto s1 = handlefy(
      StringPrimitive::createEfficient(
          runtime, createASCIIRef(narrowShort.c_str())),
      lv.s1);
  auto s2 = handlefy(
      StringPrimitive::createEfficient(
          runtime, createUTF16Ref(wideShort.c_str())),
      lv.s2);
  auto s3 = handlefy(
      StringPrimitive::createEfficient(runtime, std::move(narrowShort)), lv.s3);
  auto s4 = handlefy(
      StringPrimitive::createEfficient(runtime, std::move(wideShort)), lv.s4);
  for (auto s : {s1, s2, s3, s4}) {
    EXPECT_TRUE(s->equals(s1.get()));
    EXPECT_EQ(3, s->getStringLength());
    EXPECT_FALSE(s->isExternal());
  }

  size_t longLength = StringPrimitive::EXTERNAL_STRING_MIN_SIZE;
  std::string narrowLong(longLength, '!');
  std::u16string wideLong(longLength, u'!');
  auto e1 = handlefy(
      StringPrimitive::createEfficient(
          runtime, createASCIIRef(narrowLong.c_str())),
      lv.e1);
  auto e2 = handlefy(
      StringPrimitive::createEfficient(
          runtime, createUTF16Ref(wideLong.c_str())),
      lv.e2);
  auto e3 = handlefy(
      StringPrimitive::createEfficient(runtime, std::move(narrowLong)), lv.e3);
  auto e4 = handlefy(
      StringPrimitive::createEfficient(runtime, std::move(wideLong)), lv.e4);
  for (auto s : {e1, e2, e3, e4}) {
    EXPECT_TRUE(s->equals(e1.get()));
    EXPECT_EQ(longLength, s->getStringLength());
    if (s == e3 || s == e4) {
      EXPECT_TRUE(s->isExternal());
    } else {
      EXPECT_FALSE(s->isExternal());
    }
  }
}

TEST_F(StringPrimTest, CompareTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> s1;
    PinnedValue<StringPrimitive> s2;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
#define TEST_CMP(v, a, b)                              \
  {                                                    \
    auto s1 = createNoThrowForTest(runtime, a, lv.s1); \
    auto s2 = createNoThrowForTest(runtime, b, lv.s2); \
    EXPECT_EQ(v, s1->compare(s2.get()));               \
  }

  TEST_CMP(0, "", "");
  TEST_CMP(-1, "", "a");
  TEST_CMP(+1, "a", "");

  TEST_CMP(0, "123", "123");
  TEST_CMP(-1, "12", "123");
  TEST_CMP(+1, "123", "12");

  TEST_CMP(-1, "123", "4");
  TEST_CMP(+1, "4", "123");

  TEST_CMP(-1, "123", "456");
  TEST_CMP(+1, "456", "123");

#undef TEST_CMP
}

TEST_F(StringPrimTest, ConcatTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> a;
    PinnedValue<StringPrimitive> b;
    PinnedValue<StringPrimitive> a2;
    PinnedValue<StringPrimitive> b2;
    PinnedValue<StringPrimitive> res;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  {
    auto a = createNoThrowForTest(runtime, createUTF16Ref(u"abc"), lv.a);
    auto b = createNoThrowForTest(runtime, createUTF16Ref(u"def"), lv.b);
    auto strRes = StringPrimitive::concat(runtime, a, b);
    ASSERT_NE(ExecutionStatus::EXCEPTION, strRes.getStatus());
    lv.res.castAndSetHermesValue<StringPrimitive>(*strRes);
    EXPECT_TRUE(
        StringPrimitive::createStringView(runtime, lv.res)
            .equals(createUTF16Ref(u"abcdef")));
  }

  {
    auto a = createNoThrowForTest(runtime, createUTF16Ref(u""), lv.a2);
    auto b = createNoThrowForTest(runtime, createUTF16Ref(u"abc"), lv.b2);
    auto strRes = StringPrimitive::concat(runtime, a, b);
    ASSERT_NE(ExecutionStatus::EXCEPTION, strRes.getStatus());
    lv.res.castAndSetHermesValue<StringPrimitive>(*strRes);
    EXPECT_TRUE(
        StringPrimitive::createStringView(runtime, lv.res)
            .equals(createUTF16Ref(u"abc")));
  }
}

// This attempts to test that strings above a sufficient length may be freely
// memcpy'd around. This would not be true if the small-string optimization used
// an interior pointer, or if someone else maintained a pointer to the string.
template <typename StringType>
void test1StringMemcpySafety(const StringType &s) {
  // Construct a copy of the string in a buffer that is initially zeroed out.
  // A string may have an internal buffer whose last bytes are unused when the
  // string is externally allocated, and the constructor leaves them as they
  // were. In \p s they are whatever was in that memory before, which can look
  // like anything, including a pointer to the string. This isn't guaranteed to
  // always work because the constructors and the new operator may still modify
  // those bytes, however, it seems to work in practice.
  auto s1 = new (calloc(1, sizeof(StringType))) StringType(s);

  // Grub through the string's bits, looking for pointers to the interior of the
  // string.
  intptr_t start = reinterpret_cast<intptr_t>(s1);
  intptr_t end = reinterpret_cast<intptr_t>(s1 + 1);
  const intptr_t *stringGuts = reinterpret_cast<const intptr_t *>(s1);
  for (size_t i = 0; i < sizeof(StringType) / sizeof(void *); i++) {
    intptr_t p = stringGuts[i];
    EXPECT_FALSE(start <= p && p <= end) << "string size: " << s.size();
    // Mask off low bits in case it uses them as flags.
    p &= ~(intptr_t)1;
    EXPECT_FALSE(start <= p && p <= end) << "string size: " << s.size();
    p &= ~(intptr_t)2;
    EXPECT_FALSE(start <= p && p <= end) << "string size: " << s.size();
  }

  // memcpy our string and verify the buffer, when interpreted as a string, is
  // equal to the original.
  llvh::AlignedCharArrayUnion<StringType> mb;
  memcpy(mb.buffer, &s, sizeof(StringType));
  const StringType *memcpydStr =
      reinterpret_cast<const StringType *>(mb.buffer);
  EXPECT_EQ(s, *memcpydStr) << "string size: " << s.size();
  EXPECT_EQ(s.size(), memcpydStr->size()) << "string size: " << s.size();
  EXPECT_TRUE(std::equal(s.begin(), s.end(), memcpydStr->begin()))
      << "string size: " << s.size();

  // std::move a string. If any bits changed, it means the string is not memcpy
  // safe, because the move constructor does something nontrivial. Note it is
  // not the case in general that a moved-to string will be bitwise identical to
  // its source; the unused last bytes of the internal buffer may not be copied
  // by the move ctor. That is, the move ctor may be conceptually a memcpy of
  // only a prefix of the string. To avoid this, both strings are constructed
  // in buffers that are initially zeroed out.
  llvh::AlignedCharArrayUnion<StringType> savedBits;
  memcpy(savedBits.buffer, s1, sizeof(StringType));

  auto movedString =
      new (calloc(1, sizeof(StringType))) StringType(std::move(*s1));
  // We expect the move-constructed string to be bitwise identical to the string
  // before it was moved from. That is, the move ctor should be a memcpy.
  EXPECT_EQ(0, memcmp(movedString, savedBits.buffer, sizeof(StringType)))
      << "string size: " << s.size();
  // Sanity check: the moved-from string should have changed, e.g. zeroed
  // pointer.
  EXPECT_NE(0, memcmp(s1, savedBits.buffer, sizeof(StringType)))
      << "string size: " << s.size();
  movedString->~StringType();
  free(movedString);
  s1->~StringType();
  free(s1);
}

TEST_F(StringPrimTest, StringsAreMemcpySafe) {
  for (size_t length = StringPrimitive::EXTERNAL_STRING_MIN_SIZE; length < 2048;
       length++) {
    test1StringMemcpySafety(std::string(length, '!'));
    test1StringMemcpySafety(std::u16string(length, u'!'));
  }
}

/// Containers (including strings) are not memcpy-safe in Microsoft STL in debug
/// mode, because they contain a pointer to a "container proxy", which in turn
/// points back to the container. memcpy() of the container leaves the proxy
/// pointing to garbage.
/// We statically detect and work around this in our CopyableBasicString. The
/// purpose of this test is to crash if we detected wrong.
TEST_F(StringPrimTest, StringsAreMemcpySafeMicrosoftSTL) {
  using Str = CopyableBasicString<char>;
  Str *orig = new (::malloc(sizeof(Str))) Str(100, 'a');
  Str *copy = (Str *)::malloc(sizeof(Str));
  ::memcpy((void *)copy, orig, sizeof(Str));
  ::memset((void *)orig, 0xAA, sizeof(Str));
  ::free(orig);

  ASSERT_EQ(100, copy->size());
  // This should crash.
  copy->append(&copy->data()[0], &copy->data()[50]);

  copy->~Str();
  ::free(copy);
}

TEST_F(StringPrimTest, FastConcatTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> a;
    PinnedValue<StringPrimitive> b;
    PinnedValue<StringPrimitive> tmp;
    PinnedValue<BufferedASCIIStringPrimitive> resASCII_1;
    PinnedValue<BufferedASCIIStringPrimitive> resASCII_2;
    PinnedValue<BufferedASCIIStringPrimitive> resASCII_3;
    PinnedValue<BufferedUTF16StringPrimitive> resUTF_1;
    PinnedValue<BufferedUTF16StringPrimitive> resUTF_2;
    PinnedValue<BufferedUTF16StringPrimitive> resUTF_3;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<HermesValue> cr{ExecutionStatus::EXCEPTION};
  std::string bigStrA(300, 'a');
  std::string strB("small");

  //=======================================
  // ASCII + ASCII
  auto a = createNoThrowForTest(runtime, bigStrA, lv.a);
  auto b = createNoThrowForTest(runtime, strB, lv.b);
  cr = StringPrimitive::concat(runtime, a, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resASCII_1.castAndSetHermesValue<BufferedASCIIStringPrimitive>(*cr);

  std::string asciiStr1 = bigStrA + strB;
  auto asciiRef = lv.resASCII_1->getStringRef<char>();
  EXPECT_TRUE(asciiRef.size() == asciiStr1.size());
  EXPECT_TRUE(std::equal(asciiStr1.begin(), asciiStr1.end(), asciiRef.begin()));

  //=======================================
  // Add more ASCII
  cr = StringPrimitive::concat(runtime, lv.resASCII_1, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resASCII_2.castAndSetHermesValue<BufferedASCIIStringPrimitive>(*cr);

  // The same buffer must have been reused.
  EXPECT_TRUE(
      lv.resASCII_1->testGetConcatBuffer() ==
      lv.resASCII_2->testGetConcatBuffer());

  std::string asciiStr2 = asciiStr1 + strB;
  asciiRef = lv.resASCII_2->getStringRef<char>();
  EXPECT_TRUE(asciiRef.size() == asciiStr2.size());
  EXPECT_TRUE(std::equal(asciiStr2.begin(), asciiStr2.end(), asciiRef.begin()));

  //=======================================
  // Append some the first result again.
  cr = StringPrimitive::concat(runtime, lv.resASCII_1, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resASCII_3.castAndSetHermesValue<BufferedASCIIStringPrimitive>(*cr);

  // The buffer cannot be reused.
  EXPECT_TRUE(
      lv.resASCII_3->testGetConcatBuffer() !=
      lv.resASCII_1->testGetConcatBuffer());

  std::string asciiStr3 = asciiStr1 + strB;
  asciiRef = lv.resASCII_3->getStringRef<char>();
  EXPECT_TRUE(asciiRef.size() == asciiStr3.size());
  EXPECT_TRUE(std::equal(asciiStr3.begin(), asciiStr3.end(), asciiRef.begin()));

  //=======================================
  // ASCII + UTF16
  std::u16string strC(u"utf16\u1234");
  b = createNoThrowForTest(runtime, UTF16Ref(strC.data(), strC.size()), lv.tmp);
  cr = StringPrimitive::concat(runtime, lv.resASCII_2, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resUTF_1.castAndSetHermesValue<BufferedUTF16StringPrimitive>(*cr);

  std::u16string utfStr1;
  utfStr1.append(asciiStr2.begin(), asciiStr2.end());
  utfStr1.append(strC);
  auto utf16Ref = lv.resUTF_1->getStringRef<char16_t>();
  EXPECT_TRUE(utf16Ref.size() == utfStr1.size());
  EXPECT_TRUE(std::equal(utfStr1.begin(), utfStr1.end(), utf16Ref.begin()));

  //=======================================
  // UTF16 + ASCII
  cr = StringPrimitive::concat(runtime, lv.resUTF_1, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resUTF_2.castAndSetHermesValue<BufferedUTF16StringPrimitive>(*cr);

  // The same buffer must have been reused.
  EXPECT_TRUE(
      lv.resUTF_1->testGetConcatBuffer() == lv.resUTF_2->testGetConcatBuffer());

  std::u16string utfStr2 = utfStr1 + strC;
  utf16Ref = lv.resUTF_2->getStringRef<char16_t>();
  EXPECT_TRUE(utf16Ref.size() == utfStr2.size());
  EXPECT_TRUE(std::equal(utfStr2.begin(), utfStr2.end(), utf16Ref.begin()));

  //=======================================
  // Add some more UTF16 to lv.resUTF_1
  cr = StringPrimitive::concat(runtime, lv.resUTF_1, b);
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  lv.resUTF_3.castAndSetHermesValue<BufferedUTF16StringPrimitive>(*cr);

  // The buffer cannot be reused.
  EXPECT_TRUE(
      lv.resUTF_1->testGetConcatBuffer() != lv.resUTF_3->testGetConcatBuffer());

  std::u16string utfStr3 = utfStr1 + strC;
  utf16Ref = lv.resUTF_3->getStringRef<char16_t>();
  EXPECT_TRUE(utf16Ref.size() == utfStr3.size());
  EXPECT_TRUE(std::equal(utfStr3.begin(), utfStr3.end(), utf16Ref.begin()));
}

/// The operand widths of a concatenation.
struct ConcatWidths {
  bool xASCII;
  bool yASCII;
  const char *name;
};

/// Every pair of operand widths. The first three are those that a short
/// concat copies directly; ASCII + UTF-16, last, goes through a
/// StringBuilder.
static constexpr ConcatWidths kConcatWidths[] = {
    {false, true, "UTF-16 + ASCII"},
    {true, true, "ASCII + ASCII"},
    {false, false, "UTF-16 + UTF-16"},
    {true, false, "ASCII + UTF-16"},
};

/// The number of entries of kConcatWidths that a short concat copies
/// directly: all but the last.
static constexpr unsigned kNumDirectConcatWidths = 3;
static_assert(
    std::size(kConcatWidths) == kNumDirectConcatWidths + 1 &&
        kConcatWidths[kNumDirectConcatWidths].xASCII &&
        !kConcatWidths[kNumDirectConcatWidths].yASCII,
    "ASCII + UTF-16 must be the one entry after the directly copied ones");

/// \return \p len code units for a concat operand: ASCII letters if \p ascii,
/// otherwise UTF-16 code units of which the first is not ASCII (so that the
/// string is stored as UTF-16) and every third is. \p seed varies the
/// contents.
static std::u16string
concatOperandUnits(bool ascii, uint32_t len, uint32_t seed) {
  std::u16string units;
  for (uint32_t i = 0; i < len; ++i) {
    uint32_t k = i + seed;
    if (ascii || i % 3 == 2)
      units.push_back(u'a' + k % 26);
    else
      units.push_back(0x3b1 + k % 20);
  }
  return units;
}

/// Create a string of the code units \p units in \p out: an ASCII string if
/// \p ascii (\p units must then be ASCII), a UTF-16 one otherwise. If
/// \p external, the string is made by createEfficient from a moved
/// std::string or std::u16string, which makes an external string when there
/// are at least EXTERNAL_STRING_MIN_SIZE units; otherwise it is made by
/// StringPrimitive::create from a ref.
static void createConcatOperand(
    Runtime &runtime,
    const std::u16string &units,
    bool ascii,
    bool external,
    PinnedValue<StringPrimitive> &out) {
  CallResult<HermesValue> cr{ExecutionStatus::EXCEPTION};
  if (ascii) {
    std::string str(units.begin(), units.end());
    cr = external
        ? StringPrimitive::createEfficient(runtime, std::move(str))
        : StringPrimitive::create(runtime, ASCIIRef(str.data(), str.size()));
  } else {
    std::u16string str(units);
    cr = external
        ? StringPrimitive::createEfficient(runtime, std::move(str))
        : StringPrimitive::create(runtime, UTF16Ref(str.data(), str.size()));
  }
  ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
  out.castAndSetHermesValue<StringPrimitive>(*cr);
  ASSERT_EQ(ascii, out->isASCII());
}

/// \return success if \p str consists of exactly the code units \p units.
static ::testing::AssertionResult hasCodeUnits(
    const StringPrimitive *str,
    const std::u16string &units) {
  if (str->getStringLength() != units.size()) {
    return ::testing::AssertionFailure()
        << "length " << str->getStringLength() << ", expected " << units.size();
  }
  for (uint32_t i = 0; i < units.size(); ++i) {
    if (str->at(i) != units[i]) {
      return ::testing::AssertionFailure()
          << "code unit " << i << " is " << unsigned(str->at(i))
          << ", expected " << unsigned(units[i]);
    }
  }
  return ::testing::AssertionSuccess();
}

/// The shape and contents of short concatenations: below
/// CONCAT_STRING_MIN_SIZE (256) the result is a flat string, at and above it
/// a buffered one; the result is ASCII exactly when both operands are; and
/// external operands are read correctly.
TEST_F(StringPrimTest, ShortConcatShapeTest) {
  static_assert(
      StringPrimitive::CONCAT_STRING_MIN_SIZE == 256,
      "the lengths below straddle CONCAT_STRING_MIN_SIZE");
  struct : public Locals {
    PinnedValue<StringPrimitive> x;
    PinnedValue<StringPrimitive> y;
    PinnedValue<StringPrimitive> result;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  for (const ConcatWidths &w : kConcatWidths) {
    for (uint32_t total : {2u, 255u, 256u, 257u}) {
      SCOPED_TRACE(::testing::Message() << w.name << ", length " << total);
      uint32_t xLen = total / 2;
      std::u16string xUnits = concatOperandUnits(w.xASCII, xLen, total);
      std::u16string yUnits =
          concatOperandUnits(w.yASCII, total - xLen, total + 1);
      ASSERT_NO_FATAL_FAILURE(
          createConcatOperand(runtime, xUnits, w.xASCII, false, lv.x));
      ASSERT_NO_FATAL_FAILURE(
          createConcatOperand(runtime, yUnits, w.yASCII, false, lv.y));
      auto cr = StringPrimitive::concat(runtime, lv.x, lv.y);
      ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
      lv.result.castAndSetHermesValue<StringPrimitive>(*cr);
      EXPECT_TRUE(hasCodeUnits(lv.result.get(), xUnits + yUnits));
      EXPECT_EQ(w.xASCII && w.yASCII, lv.result->isASCII());
      EXPECT_EQ(total >= 256, isBufferedStringPrimitive(lv.result.get()));
    }
  }

  // External operands, left or right, for the directly copied widths.
  const uint32_t extLen = StringPrimitive::EXTERNAL_STRING_MIN_SIZE;
  static_assert(
      StringPrimitive::EXTERNAL_STRING_MIN_SIZE + 100 <
          StringPrimitive::CONCAT_STRING_MIN_SIZE,
      "an external operand plus 100 characters must stay below "
      "CONCAT_STRING_MIN_SIZE");
  for (unsigned i = 0; i < kNumDirectConcatWidths; ++i) {
    const ConcatWidths &w = kConcatWidths[i];
    for (bool externalLeft : {true, false}) {
      SCOPED_TRACE(
          ::testing::Message()
          << w.name << ", external " << (externalLeft ? "left" : "right"));
      std::u16string xUnits =
          concatOperandUnits(w.xASCII, externalLeft ? extLen : 100, 3);
      std::u16string yUnits =
          concatOperandUnits(w.yASCII, externalLeft ? 100 : extLen, 5);
      ASSERT_NO_FATAL_FAILURE(
          createConcatOperand(runtime, xUnits, w.xASCII, externalLeft, lv.x));
      ASSERT_NO_FATAL_FAILURE(
          createConcatOperand(runtime, yUnits, w.yASCII, !externalLeft, lv.y));
      ASSERT_TRUE((externalLeft ? lv.x : lv.y)->isExternal());
      auto cr = StringPrimitive::concat(runtime, lv.x, lv.y);
      ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
      lv.result.castAndSetHermesValue<StringPrimitive>(*cr);
      EXPECT_TRUE(hasCodeUnits(lv.result.get(), xUnits + yUnits));
      EXPECT_EQ(w.xASCII && w.yASCII, lv.result->isASCII());
      EXPECT_FALSE(isBufferedStringPrimitive(lv.result.get()));
    }
  }
}

// The test below observes collections through the young-generation counter
// of HadesGC; MallocGC does not keep one.
#if HERMESVM_GCKIND == _HERMESVM_GCVALUE_HADES

/// A runtime whose GC overwrites the dead young generation after every young
/// collection, so that an operand read at its location from before a
/// collection reads garbage in any build, not only where a Debug build
/// clears or poisons it.
class ShortConcatGCTest : public RuntimeTestFixtureBase {
 public:
  ShortConcatGCTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(
                    GCConfig::Builder(kTestGCConfigBuilder)
                        .withOverwriteDeadYGObjects(true)
                        .build())
                .build()) {}
};

/// \return the number of young-generation collections run so far.
static unsigned youngGenCollections(Runtime &runtime) {
  GCBase::HeapInfo info;
  runtime.getHeap().getHeapInfo(info);
  return info.youngGenStats.numCollections;
}

/// A short concat whose result allocation runs a young-generation
/// collection, which moves both operands: the result must hold the operands'
/// contents, read from where the collection moved them. Whether a given
/// concat collects depends on the bytes left in the young generation, so
/// each one is observed: a hit is a concat during which the young
/// collection count changed, after operands made with no collection
/// between them (so both were young).
TEST_F(ShortConcatGCTest, ResultAllocationCollects) {
  struct : public Locals {
    PinnedValue<StringPrimitive> x;
    PinnedValue<StringPrimitive> y;
    PinnedValue<StringPrimitive> result;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  constexpr unsigned kMinHits = 3;
  constexpr unsigned kMaxIterations = 2000000;
  unsigned hits[kNumDirectConcatWidths] = {};
  auto enoughHits = [&hits]() {
    for (unsigned h : hits) {
      if (h < kMinHits)
        return false;
    }
    return true;
  };

  unsigned startCollections = youngGenCollections(runtime);
  unsigned iter = 0;
  for (; iter < kMaxIterations && !enoughHits(); ++iter) {
    unsigned pair = iter % kNumDirectConcatWidths;
    const ConcatWidths &w = kConcatWidths[pair];
    std::u16string xUnits =
        concatOperandUnits(w.xASCII, 40 + iter * 7 % 61, iter);
    std::u16string yUnits =
        concatOperandUnits(w.yASCII, 40 + iter * 13 % 61, iter + 1);

    unsigned c0 = youngGenCollections(runtime);
    ASSERT_NO_FATAL_FAILURE(
        createConcatOperand(runtime, xUnits, w.xASCII, false, lv.x));
    ASSERT_NO_FATAL_FAILURE(
        createConcatOperand(runtime, yUnits, w.yASCII, false, lv.y));
    unsigned c1 = youngGenCollections(runtime);
    auto cr = StringPrimitive::concat(runtime, lv.x, lv.y);
    unsigned c2 = youngGenCollections(runtime);
    ASSERT_NE(ExecutionStatus::EXCEPTION, cr);
    lv.result.castAndSetHermesValue<StringPrimitive>(*cr);
    ASSERT_TRUE(hasCodeUnits(lv.result.get(), xUnits + yUnits))
        << w.name << ", iteration " << iter;
    if (c0 == c1 && c2 != c1)
      ++hits[pair];
  }

  // The run's counts, reported when an assertion fails.
  ::testing::Message counts;
  counts << iter << " iterations, "
         << youngGenCollections(runtime) - startCollections
         << " young collections, hits:";
  for (unsigned i = 0; i < kNumDirectConcatWidths; ++i)
    counts << " " << kConcatWidths[i].name << " " << hits[i];
  for (unsigned i = 0; i < kNumDirectConcatWidths; ++i) {
    EXPECT_GE(hits[i], kMinHits)
        << kConcatWidths[i].name << "; " << counts.GetString();
  }
}

#endif // HERMESVM_GCKIND == _HERMESVM_GCVALUE_HADES

/// Run \p code, which must evaluate to a string, and store it in \p out.
static void evalToString(
    Runtime &runtime,
    const char *code,
    PinnedValue<StringPrimitive> &out) {
  hermes::hbc::CompileFlags flags;
  auto res = runtime.run(code, "", flags);
  ASSERT_NE(ExecutionStatus::EXCEPTION, res);
  ASSERT_TRUE(res->isString());
  out.castAndSetHermesValue<StringPrimitive>(*res);
}

TEST_F(StringPrimTest, BuiltinsKeepASCII) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // Each builtin that assembles its result in a StringBuilder must produce an
  // ASCII string when every piece of the result is ASCII, and a UTF16 string
  // otherwise.
  struct Case {
    const char *code;
    const char16_t *expected;
    bool isASCII;
  };
  static const Case cases[] = {
      {"'abc'.repeat(4)", u"abcabcabcabc", true},
      {"'a\\u00e9'.repeat(3)", u"aéaéaé", false},
      {"[1, 'a', null, 'b'].join('-')", u"1-a--b", true},
      {"['a', '\\u00e9'].join()", u"a,é", false},
      {"['a', 'b'].join('\\u00e9')", u"aéb", false},
      // The separator is not used.
      {"['a'].join('\\u00e9')", u"a", true},
      // Elements that are converted by calling toString.
      {"[{toString() { return 'x'; }}, 1, 'y'].join()", u"x,1,y", true},
      {"[{toString() { return '\\u00e9'; }}, 1].join()", u"é,1", false},
      {"[1, 'a'].toLocaleString()", u"1,a", true},
      {"[1, {toLocaleString() { return '\\u00e9'; }}].toLocaleString()",
       u"1,é",
       false},
      {"new Uint8Array([1, 2, 3]).join()", u"1,2,3", true},
      {"new Uint8Array([1, 2]).join('\\u00e9')", u"1é2", false},
      {"new Uint8Array([1, 2]).toLocaleString()", u"1,2", true},
      {"'ab'.padStart(6, 'xy')", u"xyxyab", true},
      {"'ab'.padEnd(4, '\\u00e9')", u"abéé", false},
      {"'\\u00e9'.padStart(3)", u"  é", false},
      {"'ABC'.toLowerCase()", u"abc", true},
      {"'abc'.toUpperCase()", u"ABC", true},
      {"String.fromCharCode(97, 98, 99)", u"abc", true},
      {"String.fromCharCode(97, 233)", u"aé", false},
      {"String(Symbol('ab'))", u"Symbol(ab)", true},
      {"String(Symbol('\\u00e9'))", u"Symbol(é)", false},
      {"String(new Error('m'))", u"Error: m", true},
      {"String(new Error('\\u00e9'))", u"Error: é", false},
      {"Object.prototype.toString.call({[Symbol.toStringTag]: 'T'})",
       u"[object T]",
       true},
      {"Object.prototype.toString.call({[Symbol.toStringTag]: '\\u00e9'})",
       u"[object é]",
       false},
      {"var k = 'ab';"
       "Object.getOwnPropertyDescriptor({get [k]() {}}, k).get.name",
       u"get ab",
       true},
      {"var k = '\\u00e9';"
       "Object.getOwnPropertyDescriptor({get [k]() {}}, k).get.name",
       u"get é",
       false},
  };
  for (const Case &c : cases) {
    SCOPED_TRACE(c.code);
    evalToString(runtime, c.code, lv.str);
    EXPECT_EQ(c.isASCII, lv.str->isASCII());
    EXPECT_TRUE(
        StringPrimitive::createStringView(runtime, lv.str)
            .equals(createUTF16Ref(c.expected)));
  }

  // Exactly long enough to be allocated as an external string. It must also
  // fit the test heap: external memory counts against the max heap size,
  // which MallocGC enforces exactly.
  const uint32_t externalLen = StringPrimitive::EXTERNAL_STRING_THRESHOLD;
  const std::string longCode =
      "'a'.repeat(" + std::to_string(externalLen) + ")";
  evalToString(runtime, longCode.c_str(), lv.str);
  EXPECT_TRUE(lv.str->isExternal());
  EXPECT_TRUE(lv.str->isASCII());
  EXPECT_EQ(externalLen, lv.str->getStringLength());
}

TEST_F(StringPrimTest, ExternalFromUTF16KeepsASCII) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // Long enough to be allocated as an external string.
  const size_t len = 1 << 17;
  const std::u16string ascii(len, u'a');
  std::u16string nonASCII(len, u'a');
  nonASCII.back() = u'é';

  /// Store \p res in lv.str and check that it holds \p expected, encoded as
  /// ASCII exactly when \p isASCII.
  auto check = [&](CallResult<HermesValue> res,
                   const std::u16string &expected,
                   bool isASCII) {
    ASSERT_NE(ExecutionStatus::EXCEPTION, res);
    lv.str.castAndSetHermesValue<StringPrimitive>(*res);
    EXPECT_EQ(isASCII, lv.str->isASCII());
    EXPECT_TRUE(
        StringPrimitive::createStringView(runtime, lv.str)
            .equals(UTF16Ref(expected.data(), expected.size())));
  };

  check(
      StringPrimitive::create(runtime, UTF16Ref(ascii.data(), len)),
      ascii,
      true);
  check(
      StringPrimitive::create(runtime, UTF16Ref(nonASCII.data(), len)),
      nonASCII,
      false);
  check(
      StringPrimitive::createWithKnownEncoding(
          runtime, UTF16Ref(ascii.data(), len), true),
      ascii,
      true);
  check(
      StringPrimitive::createWithKnownEncoding(
          runtime, UTF16Ref(nonASCII.data(), len), false),
      nonASCII,
      false);

  // An oversized length is rejected before anything is read, including ones
  // that would wrap to an external or a dynamic length if narrowed to 32 bits.
  std::vector<size_t> oversized{size_t(StringPrimitive::MAX_STRING_LENGTH) + 1};
  if (sizeof(size_t) > sizeof(uint32_t)) {
    oversized.push_back((size_t(1) << 32) + len);
    oversized.push_back((size_t(1) << 32) + 2);
  }
  for (size_t badLen : oversized) {
    UTF16Ref bad(ascii.data(), badLen);
    EXPECT_EQ(
        ExecutionStatus::EXCEPTION, StringPrimitive::create(runtime, bad));
    runtime.clearThrownValue();
    EXPECT_EQ(
        ExecutionStatus::EXCEPTION,
        StringPrimitive::createWithKnownEncoding(runtime, bad, true));
    runtime.clearThrownValue();
  }

  // JSON.stringify assembles its result in a UTF16 buffer.
  evalToString(runtime, "JSON.stringify('a'.repeat(1 << 17))", lv.str);
  EXPECT_TRUE(lv.str->isASCII());
  EXPECT_EQ((1u << 17) + 2, lv.str->getStringLength());
}

// Well-formed and malformed UTF-8 are converted by different functions. The
// second one must continue where the first one stopped, both in the input and
// in the output. These are different numbers after a character that is not
// ASCII.
TEST_F(StringPrimTest, CreateEfficientMalformedUTF8) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str;
    PinnedValue<JSObject> error;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);

  const std::pair<std::string, std::u16string> prefixes[] = {
      {"", u""},
      {"ab", u"ab"},
      {"\xC3\xA9", u"\u00E9"},
      {"ab\xC3\xA9 \xE4\xBD\xA0 \xF0\x9F\x91\x8D",
       u"ab\u00E9 \u4F60 \U0001F44D"},
      {std::string(100, 'a') + "\xE4\xBD\xA0" + std::string(100, 'b'),
       std::u16string(100, u'a') + u"\u4F60" + std::u16string(100, u'b')},
  };
  const char16_t *const illegal = u"Malformed UTF8 input: illegal sequence";
  const char16_t *const partial =
      u"Malformed UTF8 input: partial character in input";
  const std::pair<std::string, const char16_t *> suffixes[] = {
      {"\xFFuvwxyz", illegal},
      {"\x80yz", illegal},
      // Overlong.
      {"\xC0\x80yz", illegal},
      // A surrogate.
      {"\xED\xA0\xBDyz", illegal},
      // Not complete, in the middle and at the end.
      {"\xE4\xBDyz", illegal},
      {"\xE4\xBD", partial},
      {"\xF0\x9F\x91", partial},
  };

  for (const auto &[prefix8, prefix16] : prefixes) {
    auto create = [&](const std::string &utf8, bool ignoreErrors) {
      return StringPrimitive::createEfficient(
          runtime,
          UTF8Ref(reinterpret_cast<const uint8_t *>(utf8.data()), utf8.size()),
          ignoreErrors);
    };

    for (bool ignoreErrors : {false, true}) {
      auto res = create(prefix8, ignoreErrors);
      ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
      lv.str.castAndSetHermesValue<StringPrimitive>(*res);
      EXPECT_TRUE(StringPrimitive::createStringView(runtime, lv.str)
                      .equals(createUTF16Ref(prefix16.c_str())));
    }

    for (const auto &[suffix, message] : suffixes) {
      const std::string utf8 = prefix8 + suffix;
      SCOPED_TRACE(::testing::PrintToString(utf8));

      // The string ends before the error.
      auto res = create(utf8, true);
      ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
      lv.str.castAndSetHermesValue<StringPrimitive>(*res);
      EXPECT_TRUE(StringPrimitive::createStringView(runtime, lv.str)
                      .equals(createUTF16Ref(prefix16.c_str())));

      res = create(utf8, false);
      ASSERT_EQ(ExecutionStatus::EXCEPTION, res.getStatus());
      lv.error.castAndSetHermesValue<JSObject>(runtime.getThrownValue());
      runtime.clearThrownValue();
      EXPECT_EQ(*runtime.RangeErrorPrototype, lv.error->getParent(runtime));
      auto messageRes = JSObject::getNamed_RJS(
          lv.error, runtime, Predefined::getSymbolID(Predefined::message));
      ASSERT_EQ(ExecutionStatus::RETURNED, messageRes.getStatus());
      lv.str.castAndSetHermesValue<StringPrimitive>(messageRes->get());
      EXPECT_TRUE(StringPrimitive::createStringView(runtime, lv.str)
                      .equals(createUTF16Ref(message)));
    }
  }
}
} // namespace
