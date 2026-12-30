/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JSLib/Base64Util.h"

#include "hermes/VM/StringBuilder.h"
#include "hermes/VM/StringView.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <type_traits>

namespace hermes {
namespace vm {

namespace {

/// The standard Base64 alphabet.
constexpr char kBase64Chars[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/// The base64url alphabet.
constexpr char kBase64UrlChars[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

/// Maps a byte to its 6-bit value in an alphabet, or to -1 if the alphabet does
/// not contain the byte.
using DecodeTable = std::array<int8_t, 256>;

/// \return the decode table for \p alphabet.
constexpr DecodeTable makeDecodeTable(const char (&alphabet)[65]) {
  DecodeTable table{};
  for (int8_t &value : table)
    value = -1;
  for (int i = 0; i < 64; ++i)
    table[alphabet[i]] = static_cast<int8_t>(i);
  return table;
}

/// Decode table for the standard Base64 alphabet.
constexpr DecodeTable kBase64DecTable = makeDecodeTable(kBase64Chars);
/// Decode table for the base64url alphabet.
constexpr DecodeTable kBase64UrlDecTable = makeDecodeTable(kBase64UrlChars);

/// \return the code unit \p c as an unsigned number.
template <typename T>
inline uint32_t toCodeUnit(T c) {
  return static_cast<std::make_unsigned_t<T>>(c);
}

/// \return the entry of \p table for \p c, or -1 if \p c is not a byte.
template <typename T>
inline int lookup(const DecodeTable &table, T c) {
  const uint32_t index = toCodeUnit(c);
  return index < table.size() ? table[index] : -1;
}

/// Returns true if c is an ASCII whitespace character per the Infra Standard.
/// Used by both WHATWG forgiving-base64 and TC39 FromBase64.
template <typename T>
inline bool isWhitespace(T c) {
  return (
      c == '\x09' || c == '\x0A' || c == '\x0C' || c == '\x0D' || c == '\x20');
}

/// \return the number of ASCII whitespace characters in \p str.
template <typename T>
uint32_t countWhitespace(llvh::ArrayRef<T> str) {
  uint32_t count = 0;
  // The constant size of a block and the 8-bit counter let the compiler
  // vectorize the inner loop, even when it optimizes for size.
  constexpr size_t kBlockSize = 128;
  for (; str.size() >= kBlockSize; str = str.drop_front(kBlockSize)) {
    uint8_t blockCount = 0;
    for (size_t i = 0; i < kBlockSize; ++i)
      blockCount += isWhitespace(str.data()[i]);
    count += blockCount;
  }
  for (T c : str) {
    // One comparison is enough for most characters.
    if (LLVM_UNLIKELY(toCodeUnit(c) <= 0x20) && isWhitespace(c))
      ++count;
  }
  return count;
}

/// Decode up to \p maxChunks chunks of 4 characters from \p src to \p out.
/// Stop at the first chunk with a character that is not in the alphabet of
/// \p table.
/// \return the number of decoded chunks.
template <typename T, typename OutT>
inline uint32_t decodeChunks(
    const DecodeTable &table,
    const T *src,
    OutT *out,
    uint32_t maxChunks) {
  // Advance pointers and not an index, for which Clang generates a slower loop.
  const T *const start = src;
  const T *const end = src + maxChunks * 4;
  for (; src != end; src += 4, out += 3) {
    const uint32_t c0 = toCodeUnit(src[0]);
    const uint32_t c1 = toCodeUnit(src[1]);
    const uint32_t c2 = toCodeUnit(src[2]);
    const uint32_t c3 = toCodeUnit(src[3]);
    // Never true if T is char.
    if (LLVM_UNLIKELY((c0 | c1 | c2 | c3) > 0xFF))
      break;
    const int a = table[c0];
    const int b = table[c1];
    const int c = table[c2];
    const int d = table[c3];
    if (LLVM_UNLIKELY((a | b | c | d) < 0))
      break;
    const uint32_t chunk = (a << 18) | (b << 12) | (c << 6) | d;
    out[0] = static_cast<OutT>(chunk >> 16);
    out[1] = static_cast<OutT>((chunk >> 8) & 0xFF);
    out[2] = static_cast<OutT>(chunk & 0xFF);
  }
  return static_cast<uint32_t>((src - start) / 4);
}

/// Implements fromBase64() for the \p length characters at \p str.
template <typename T>
Base64DecodeResult fromBase64Impl(
    const T *str,
    uint32_t length,
    const DecodeTable &table,
    LastChunkHandling lastChunkHandling,
    uint8_t *out,
    uint32_t maxLength) {
  uint32_t index = 0;
  uint32_t written = 0;
  // Step 10: Repeat. Every iteration starts and ends between two chunks.
  for (;;) {
    // Decode the chunks which consist only of characters of the alphabet.
    const uint32_t n = decodeChunks(
        table,
        str + index,
        out + written,
        std::min((length - index) / 4, (maxLength - written) / 3));
    index += n * 4;
    written += n * 3;

    // Everything before this index is decoded.
    const uint32_t read = index;
    // Step 10.12.5: Exit if we've reached maxLength.
    if (written == maxLength)
      return {read, written, false, 0};

    // Collect the characters of the next chunk one by one.
    uint32_t chunk = 0;
    uint32_t chunkLen = 0;
    uint32_t numPadding = 0;
    for (; index < length && chunkLen < 4; ++index) {
      const T c = str[index];
      const int value = lookup(table, c);
      if (value < 0) {
        // Step 10.1: Skip ASCII whitespace.
        if (isWhitespace(c))
          continue;
        // Step 10.5: Padding completes a chunk of 2 or 3 characters.
        if (c == '=' && chunkLen >= 2 && chunkLen + numPadding < 4) {
          ++numPadding;
          continue;
        }
        return {read, written, true, index};
      }
      // Only whitespace can follow the padding.
      if (numPadding > 0)
        return {read, written, true, index};
      // Step 10.8-10.9: Stop if the bytes of this chunk do not fit.
      if (chunkLen > maxLength - written)
        return {read, written, false, 0};
      chunk = (chunk << 6) | value;
      ++chunkLen;
    }

    // Step 10.12: Decode a complete chunk.
    if (chunkLen == 4) {
      out[written++] = static_cast<uint8_t>(chunk >> 16);
      out[written++] = static_cast<uint8_t>(chunk >> 8);
      out[written++] = static_cast<uint8_t>(chunk);
      continue;
    }

    // Step 10.2: This is the end of the string.
    if (chunkLen == 0)
      return {index, written, false, 0};
    if (chunkLen + numPadding < 4) {
      // The padding is missing or incomplete.
      if (lastChunkHandling == LastChunkHandling::StopBeforePartial)
        return {read, written, false, 0};
      if (chunkLen == 1 || numPadding > 0 ||
          lastChunkHandling == LastChunkHandling::Strict)
        return {read, written, true, index};
    }

    // DecodeFinalBase64Chunk. The last 4 or 2 bits do not belong to a byte.
    // Only strict mode requires them to be 0.
    const uint32_t extraBits = chunkLen == 2 ? 4 : 2;
    if (lastChunkHandling == LastChunkHandling::Strict &&
        (chunk & ((1u << extraBits) - 1)))
      return {read, written, true, index};
    chunk >>= extraBits;
    if (chunkLen == 3)
      out[written++] = static_cast<uint8_t>(chunk >> 8);
    out[written++] = static_cast<uint8_t>(chunk);
    return {index, written, false, 0};
  }
}

} // namespace

template <typename T>
bool base64Encode(
    llvh::ArrayRef<T> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding) {
  const size_t strLength = str.size();
  if (strLength == 0)
    return true;

  const char *const chars = useBase64url ? kBase64UrlChars : kBase64Chars;
  char *const start = builder.getASCIIPointerForWrite();
  char *out = start;

  // An implementation of the algorithm at
  // https://www.rfc-editor.org/rfc/rfc4648#section-4
  const T *p = str.begin();
  for (const T *const end = p + strLength / 3 * 3; p != end; p += 3, out += 4) {
    const uint32_t a = toCodeUnit(p[0]);
    const uint32_t b = toCodeUnit(p[1]);
    const uint32_t c = toCodeUnit(p[2]);
    if (LLVM_UNLIKELY((a | b | c) > 0xFF))
      return false;
    const uint32_t chunk = (a << 16) | (b << 8) | c;
    out[0] = chars[chunk >> 18];
    out[1] = chars[(chunk >> 12) & 0x3F];
    out[2] = chars[(chunk >> 6) & 0x3F];
    out[3] = chars[chunk & 0x3F];
  }

  if (p != str.end()) {
    // One or two characters are left.
    const bool isTwo = p + 1 != str.end();
    const uint32_t a = toCodeUnit(p[0]);
    const uint32_t b = isTwo ? toCodeUnit(p[1]) : 0;
    if (LLVM_UNLIKELY((a | b) > 0xFF))
      return false;
    const uint32_t chunk = (a << 16) | (b << 8);
    *out++ = chars[chunk >> 18];
    *out++ = chars[(chunk >> 12) & 0x3F];
    if (isTwo)
      *out++ = chars[(chunk >> 6) & 0x3F];
    else if (!omitPadding)
      *out++ = '=';
    if (!omitPadding)
      *out++ = '=';
  }

  builder.advance(static_cast<uint32_t>(out - start));
  return true;
}

template bool base64Encode(
    llvh::ArrayRef<char> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding);
template bool base64Encode(
    llvh::ArrayRef<char16_t> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding);
template bool base64Encode(
    llvh::ArrayRef<uint8_t> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding);

template <typename T>
OptValue<uint32_t> base64DecodeOutputLength(llvh::ArrayRef<T> str) {
  // Figure out the actual string length after ignoring all whitespaces.
  uint32_t strLength = str.size() - countWhitespace(str);

  // If strLength divides by 4 leaving a remainder of 1, then this is for sure
  // not a valid base64 encoded data because there cannot be 3 '=' padding
  // characters.
  if (strLength % 4 == 1) {
    return llvh::None;
  }

  if (strLength % 4 == 0) {
    // The last character or the last 2 characters may be the padding character.
    uint32_t numPadding = 0;
    for (const T *p = str.end(); p != str.begin();) {
      const T c = *--p;
      if (c == '=') {
        if (++numPadding == 2)
          break;
      } else if (!isWhitespace(c)) {
        break;
      }
    }
    strLength -= numPadding;
  }

  // Every character has 6 bits. An incomplete byte at the end is dropped.
  return static_cast<uint32_t>(uint64_t{3} * strLength / 4);
}

template OptValue<uint32_t> base64DecodeOutputLength(llvh::ArrayRef<char> str);
template OptValue<uint32_t> base64DecodeOutputLength(
    llvh::ArrayRef<char16_t> str);

template <typename T>
bool base64Decode(llvh::ArrayRef<T> str, StringBuilder &builder) {
  if (str.empty())
    return true;

  const uint32_t outLength = builder.maxLength() - builder.currentLength();
  char16_t *const out = builder.getUTF16PointerForWrite();
  uint32_t written = 0;
  // The low bufSize bits of buf are decoded, but not written yet.
  uint32_t buf = 0;
  uint32_t bufSize = 0;
  const uint32_t length = str.size();
  for (uint32_t index = 0; index < length; ++index) {
    const T c = str[index];
    const int value = lookup(kBase64DecTable, c);
    if (value < 0) {
      if (isWhitespace(c))
        continue;
      // Padding, or an invalid character. If it is invalid, or if the padding
      // is not at the end, fewer than outLength characters are written.
      break;
    }

    buf = (buf << 6) | value;
    bufSize += 6;
    if (bufSize < 8)
      continue;
    bufSize -= 8;
    assert(written < outLength && "The string is too short");
    out[written++] = (buf >> bufSize) & 0xFF;

    // At the end of a chunk, decode the chunks that follow without whitespace.
    // Doing it only here keeps strings of a few characters cheap.
    if (bufSize == 0) {
      const uint32_t n = decodeChunks(
          kBase64DecTable,
          str.data() + index + 1,
          out + written,
          std::min((length - index - 1) / 4, (outLength - written) / 3));
      index += n * 4;
      written += n * 3;
    }
  }

  if (written != outLength)
    return false;
  builder.advance(outLength);
  return true;
}

template bool base64Decode(llvh::ArrayRef<char> str, StringBuilder &builder);
template bool base64Decode(
    llvh::ArrayRef<char16_t> str,
    StringBuilder &builder);

//===----------------------------------------------------------------------===//
// TC39 FromBase64 Algorithm
// https://tc39.es/proposal-arraybuffer-base64/spec/#sec-frombase64
//===----------------------------------------------------------------------===//

Base64DecodeResult fromBase64(
    StringView input,
    bool useBase64url,
    LastChunkHandling lastChunkHandling,
    uint8_t *out,
    uint32_t maxLength) {
  // Step 3: If maxLength is 0, return immediately. An empty string has the same
  // result.
  if (maxLength == 0 || input.empty())
    return {0, 0, false, 0};

  const DecodeTable &table =
      useBase64url ? kBase64UrlDecTable : kBase64DecTable;
  auto decode = [&](const auto *str) {
    return fromBase64Impl(
        str, input.length(), table, lastChunkHandling, out, maxLength);
  };
  return input.isASCII() ? decode(input.castToCharPtr())
                         : decode(input.castToChar16Ptr());
}

} // namespace vm
} // namespace hermes
