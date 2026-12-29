/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/Base64.h"

namespace hermes {

constexpr std::array<int8_t, 256> kBase64DecMap = [] {
  std::array<int8_t, 256> table{};
  for (auto &v : table)
    v = -1;
  for (int i = 0; i < 26; ++i) {
    table['A' + i] = static_cast<int8_t>(i);
    table['a' + i] = static_cast<int8_t>(i + 26);
  }
  for (int i = 0; i < 10; ++i) {
    table['0' + i] = static_cast<int8_t>(i + 52);
  }
  table['+'] = 62;
  table['/'] = 63;
  return table;
}();

llvh::Optional<std::string> base64Decode(llvh::StringRef input) {
  size_t inputLen = input.size();
  if (inputLen == 0)
    return std::string();

  const size_t rem = inputLen % 4;
  if (rem == 1)
    return llvh::None;

  // Determine the number of non-padding characters and exact output length.
  size_t effectiveLen = inputLen;
  if (rem == 0) {
    if (input[inputLen - 1] == '=') {
      effectiveLen--;
      if (input[inputLen - 2] == '=')
        effectiveLen--;
    }
  }

  const size_t fullGroups = effectiveLen / 4;
  const size_t tailChars = effectiveLen % 4;
  // tailChars can be 0, 2, or 3 (rem == 1 already rejected; 2 '=' leaves 2).
  const size_t outputLen =
      fullGroups * 3 + (tailChars == 0 ? 0 : tailChars - 1);

  std::string output;
  output.resize(outputLen);

  const unsigned char *src =
      reinterpret_cast<const unsigned char *>(input.data());
  char *dst = &output[0];
  const int8_t *const table = kBase64DecMap.data();

  // Fast path: decode 4 characters -> 3 bytes per iteration.
  const unsigned char *const fullEnd = src + fullGroups * 4;
  while (src < fullEnd) {
    int a = table[src[0]];
    int b = table[src[1]];
    int c = table[src[2]];
    int d = table[src[3]];
    if (LLVM_UNLIKELY((a | b | c | d) < 0))
      return llvh::None;
    uint32_t v = (static_cast<uint32_t>(a) << 18) |
        (static_cast<uint32_t>(b) << 12) | (static_cast<uint32_t>(c) << 6) |
        static_cast<uint32_t>(d);
    dst[0] = static_cast<char>(v >> 16);
    dst[1] = static_cast<char>(v >> 8);
    dst[2] = static_cast<char>(v);
    src += 4;
    dst += 3;
  }

  // Decode trailing 2 or 3 non-padding characters.
  if (tailChars == 2) {
    int a = table[src[0]];
    int b = table[src[1]];
    if (LLVM_UNLIKELY((a | b) < 0))
      return llvh::None;
    uint32_t v = (static_cast<uint32_t>(a) << 6) | static_cast<uint32_t>(b);
    dst[0] = static_cast<char>(v >> 4);
  } else if (tailChars == 3) {
    int a = table[src[0]];
    int b = table[src[1]];
    int c = table[src[2]];
    if (LLVM_UNLIKELY((a | b | c) < 0))
      return llvh::None;
    uint32_t v = (static_cast<uint32_t>(a) << 12) |
        (static_cast<uint32_t>(b) << 6) | static_cast<uint32_t>(c);
    dst[0] = static_cast<char>(v >> 10);
    dst[1] = static_cast<char>(v >> 2);
  }

  return output;
}

llvh::Optional<std::string> parseJSONBase64DataURL(llvh::StringRef url) {
  // data:
  if (!url.consume_front("data:"))
    return llvh::None;

  // [<mediatype>]
  // This is limited to JSON at this moment.
  if (!url.consume_front("application/json"))
    return llvh::None;

  // [;base64],
  // This is required to be presented in our case.
  if (!url.consume_front(";base64,"))
    return llvh::None;

  // <data>
  return base64Decode(url);
}

} // namespace hermes
