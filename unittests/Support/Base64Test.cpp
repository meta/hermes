/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/Base64.h"

#include "gtest/gtest.h"

using namespace hermes;

namespace {

TEST(Base64Test, DecodeEmpty) {
  EXPECT_EQ(base64Decode("").getValue(), "");
}

TEST(Base64Test, DecodePadded) {
  EXPECT_EQ(base64Decode("YQ==").getValue(), "a");
  EXPECT_EQ(base64Decode("YWI=").getValue(), "ab");
  EXPECT_EQ(base64Decode("YWJj").getValue(), "abc");
  EXPECT_EQ(base64Decode("YWJjZA==").getValue(), "abcd");
  EXPECT_EQ(base64Decode("YWJjZGU=").getValue(), "abcde");
  EXPECT_EQ(base64Decode("YWJjZGVm").getValue(), "abcdef");
}

TEST(Base64Test, DecodeUnpadded) {
  // Only 2 or 3 chars can remain
  EXPECT_EQ(base64Decode("Y"), llvh::None);
  EXPECT_EQ(base64Decode("YQ").getValue(), "a");
  EXPECT_EQ(base64Decode("YWI").getValue(), "ab");
  EXPECT_EQ(base64Decode("YWJj").getValue(), "abc");
  EXPECT_EQ(base64Decode("YWJjZ"), llvh::None);
  EXPECT_EQ(base64Decode("YWJjZA").getValue(), "abcd");
  EXPECT_EQ(base64Decode("YWJjZGU").getValue(), "abcde");
  EXPECT_EQ(base64Decode("YWJjZGVm").getValue(), "abcdef");
}

TEST(Base64Test, DecodeInvalid) {
  // Non-Base64 Ascii, i.e., not [a-z]|[A-Z]|[0-p]|\+|\/
  EXPECT_EQ(base64Decode("*"), llvh::None);
  EXPECT_EQ(base64Decode("YQ*"), llvh::None);

  // Out of Ascii range.
  EXPECT_EQ(base64Decode("\xFF"), llvh::None);

  // Padding in the middle
  EXPECT_EQ(base64Decode("YQ==YQ=="), llvh::None);

  // Extra padding
  EXPECT_EQ(base64Decode("YQ==="), llvh::None);

  // Padding in invalid positions
  EXPECT_EQ(base64Decode("YQ=A"), llvh::None);
  EXPECT_EQ(base64Decode("A==="), llvh::None);
  EXPECT_EQ(base64Decode("===="), llvh::None);
  EXPECT_EQ(base64Decode("YQ="), llvh::None);
  EXPECT_EQ(base64Decode("A="), llvh::None);

  // Whitespace is not accepted by Support::base64Decode
  EXPECT_EQ(base64Decode("YW Jj"), llvh::None);
}

TEST(Base64Test, DecodeAllAlphabetAndMultiBlock) {
  // Full 64-character alphabet -> 48 bytes
  auto decoded = base64Decode(
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/");
  ASSERT_TRUE(decoded.hasValue());
  ASSERT_EQ(decoded->size(), 48u);
  EXPECT_EQ(static_cast<unsigned char>((*decoded)[0]), 0x00u);
  EXPECT_EQ(static_cast<unsigned char>((*decoded)[1]), 0x10u);
  EXPECT_EQ(static_cast<unsigned char>((*decoded)[2]), 0x83u);
  EXPECT_EQ(static_cast<unsigned char>((*decoded)[47]), 0xBFu);

  // Multi-block with trailing 1-byte and 2-byte remainders (padded & unpadded)
  EXPECT_EQ(
      base64Decode("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXowMTIzNDU2Nzg5"),
      llvh::Optional<std::string>("abcdefghijklmnopqrstuvwxyz0123456789"));
  EXPECT_EQ(
      base64Decode("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXowMTIzNDU2Nzg5QQ=="),
      llvh::Optional<std::string>("abcdefghijklmnopqrstuvwxyz0123456789A"));
  EXPECT_EQ(
      base64Decode("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXowMTIzNDU2Nzg5QQ"),
      llvh::Optional<std::string>("abcdefghijklmnopqrstuvwxyz0123456789A"));
  EXPECT_EQ(
      base64Decode("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXowMTIzNDU2Nzg5QUI="),
      llvh::Optional<std::string>("abcdefghijklmnopqrstuvwxyz0123456789AB"));
  EXPECT_EQ(
      base64Decode("YWJjZGVmZ2hpamtsbW5vcHFyc3R1dnd4eXowMTIzNDU2Nzg5QUI"),
      llvh::Optional<std::string>("abcdefghijklmnopqrstuvwxyz0123456789AB"));

  // Invalid byte in a later 4-char block
  EXPECT_EQ(base64Decode("YWJjZGVmYWJjZ!Vm"), llvh::None);
  EXPECT_EQ(base64Decode("YWJjZGVm\x80WJj"), llvh::None);
}

TEST(DataURLTst, ParseDataURL) {
  EXPECT_EQ(
      parseJSONBase64DataURL("data:application/json;base64,YQ==").getValue(),
      "a");
  EXPECT_EQ(
      parseJSONBase64DataURL("data:application/json;base64,").getValue(), "");

  // Invalid data
  EXPECT_EQ(
      parseJSONBase64DataURL("data:application/json;base64,Y"), llvh::None);

  // Missing [;base64]
  EXPECT_EQ(parseJSONBase64DataURL("data:,YQ=="), llvh::None);
  EXPECT_EQ(parseJSONBase64DataURL("data:text/plain,YQ=="), llvh::None);

  // Invalid mediatype
  EXPECT_EQ(parseJSONBase64DataURL("data:html,YQ"), llvh::None);
  EXPECT_EQ(parseJSONBase64DataURL("data:text/plain,YQ=="), llvh::None);
}

} // end anonymous namespace
