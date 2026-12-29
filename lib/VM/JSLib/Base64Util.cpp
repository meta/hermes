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

#define BASE64_COMMON_CHARS \
  "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"

/// Standard Base64 encoding alphabet (+/).
constexpr char kBase64Chars[65] = BASE64_COMMON_CHARS "+/";

/// URL-safe Base64 encoding alphabet (-_).
constexpr char kBase64UrlChars[65] = BASE64_COMMON_CHARS "-_";

#undef BASE64_COMMON_CHARS

/// Sentinel in decode tables for invalid Base64 characters.
constexpr int8_t kInvalid = -1;
/// Sentinel in decode tables for Infra Standard ASCII whitespace.
constexpr int8_t kWhitespace = -2;
/// Sentinel in decode tables for '=' padding characters.
constexpr int8_t kPad = -3;

/// A lookup table that maps (Base64-encoded) bytes back to binary.
using DecodeTable = std::array<int8_t, 256>;

/// Build the decode table for \p alphabet, whose entries are 6-bit values
/// (0..63) or negative sentinels for invalid, whitespace and '=' characters.
constexpr DecodeTable makeDecodeTable(const char (&alphabet)[65]) {
  DecodeTable table{};
  for (auto &v : table)
    v = kInvalid;
  for (int i = 0; i < 64; ++i)
    table[alphabet[i]] = static_cast<int8_t>(i);
  table['='] = kPad;
  // Infra Standard ASCII whitespace: TAB, LF, FF, CR, SPACE.
  table[0x09] = kWhitespace;
  table[0x0A] = kWhitespace;
  table[0x0C] = kWhitespace;
  table[0x0D] = kWhitespace;
  table[0x20] = kWhitespace;
  return table;
}

/// Decode table for the standard Base64 alphabet (+/).
constexpr DecodeTable kBase64DecTable = makeDecodeTable(kBase64Chars);
/// Decode table for the Base64url alphabet (-_).
constexpr DecodeTable kBase64UrlDecTable = makeDecodeTable(kBase64UrlChars);

/// \return the entry of \p table for \p c, which must be in [0, 256).
inline int lookupInRange(const int8_t *table, char c) {
  return table[static_cast<unsigned char>(c)];
}
/// \return the entry of \p table for \p c, which must be in [0, 256).
/// Indexing without a cast avoids redundant masking on some compilers.
inline int lookupInRange(const int8_t *table, char16_t c) {
  return table[c];
}

/// \return the entry of \p table for \p c, or kInvalid if \p c is not ASCII.
inline int lookup(const int8_t *table, char c) {
  return lookupInRange(table, c);
}
/// \return the entry of \p table for \p c, or kInvalid if \p c is not ASCII.
inline int lookup(const int8_t *table, char16_t c) {
  return c < 256 ? lookupInRange(table, c) : kInvalid;
}

/// Returns true if c is an ASCII whitespace character per the Infra Standard.
/// Used by both WHATWG forgiving-base64 and TC39 FromBase64.
template <typename T>
inline bool isWhitespace(T c) {
  return lookup(kBase64DecTable.data(), c) == kWhitespace;
}

/// \return the number of ASCII whitespace characters in \p str.
/// Counting each block in a byte lets the compiler vectorize the inner loop.
template <typename T>
uint64_t countWhitespace(llvh::ArrayRef<T> str) {
  constexpr size_t kBlockSize = 128;
  const T *p = str.data();
  size_t len = str.size();
  uint64_t count = 0;
  for (; len >= kBlockSize; p += kBlockSize, len -= kBlockSize) {
    uint8_t blockCount = 0;
    for (size_t i = 0; i < kBlockSize; ++i) {
      T c = p[i];
      blockCount +=
          (c == 0x09) | (c == 0x0A) | (c == 0x0C) | (c == 0x0D) | (c == 0x20);
    }
    count += blockCount;
  }
  for (; len > 0; ++p, --len) {
    // All whitespace characters are <= 0x20.
    if (LLVM_UNLIKELY(static_cast<std::make_unsigned_t<T>>(*p) <= 0x20) &&
        isWhitespace(*p))
      ++count;
  }
  return count;
}

/// Store the low 3 bytes of \p v, most significant first, in \p out.
template <typename OutT>
inline void storeChunk(uint32_t v, OutT *out) {
  out[0] = static_cast<OutT>((v >> 16) & 0xFF);
  out[1] = static_cast<OutT>((v >> 8) & 0xFF);
  out[2] = static_cast<OutT>(v & 0xFF);
}

/// Decode up to \p maxChunks complete 4-character chunks from \p src into
/// \p dst, stopping at the first chunk with a non-alphabet character.
/// Keeping this loop out of line gives it more registers on some compilers.
/// \return the number of chunks decoded.
template <typename T, typename OutT>
LLVM_ATTRIBUTE_NOINLINE uint32_t
decodeChunks(const int8_t *table, const T *src, OutT *dst, uint32_t maxChunks) {
  const T *const start = src;
  const T *const end = src + maxChunks * 4;
  for (; src < end; src += 4, dst += 3) {
    if constexpr (sizeof(T) == 2) {
      // One range check for the whole chunk.
      if (LLVM_UNLIKELY((src[0] | src[1] | src[2] | src[3]) >= 128))
        break;
    }
    int a = lookupInRange(table, src[0]);
    int b = lookupInRange(table, src[1]);
    int c = lookupInRange(table, src[2]);
    int d = lookupInRange(table, src[3]);
    if (LLVM_UNLIKELY((a | b | c | d) < 0))
      break;
    storeChunk((a << 18) | (b << 12) | (c << 6) | d, dst);
  }
  return static_cast<uint32_t>((src - start) / 4);
}

/// \return the index of the first non-whitespace character at or after
/// \p index, or \p inputLen if there is none.
template <typename T>
inline uint32_t
skipWhitespace(const T *ptr, uint32_t index, uint32_t inputLen) {
  while (index < inputLen && isWhitespace(ptr[index]))
    ++index;
  return index;
}

/// Decode a partial \p chunk of \p chunkLen (2 or 3) characters that ends at
/// \p index. Only reject non-zero padding bits in strict mode
/// (throwOnExtraBits per spec).
template <typename OutT>
inline Base64DecodeResult decodeFinalChunk(
    uint32_t chunk,
    uint32_t chunkLen,
    LastChunkHandling lastChunkHandling,
    OutT *out,
    uint32_t read,
    uint32_t written,
    uint32_t index) {
  uint32_t extraBits = chunkLen == 2 ? 4 : 2;
  if (lastChunkHandling == LastChunkHandling::Strict &&
      (chunk & ((1u << extraBits) - 1)))
    return {read, written, true, index};
  uint32_t v = chunk >> extraBits;
  if (chunkLen == 3)
    out[written++] = static_cast<OutT>((v >> 8) & 0xFF);
  out[written++] = static_cast<OutT>(v & 0xFF);
  return {index, written, false, 0};
}

/// Implements TC39 FromBase64 for contiguous ASCII or UTF-16 input
/// [\p ptr, \p ptr + \p inputLen), writing at most \p maxLength decoded bytes
/// into \p out.
template <typename T, typename OutT>
Base64DecodeResult fromBase64Impl(
    const T *ptr,
    uint32_t inputLen,
    const int8_t *table,
    LastChunkHandling lastChunkHandling,
    OutT *out,
    uint32_t maxLength) {
  // Step 3: If maxLength is 0, return immediately.
  if (maxLength == 0) {
    return {0, 0, false, 0};
  }

  // Accumulate characters in a chunk of 4.
  uint32_t chunk = 0;
  uint32_t chunkLen = 0;
  uint32_t read = 0;
  uint32_t written = 0;
  uint32_t index = 0;

  // Spec uses "Repeat" (infinite loop with explicit returns).
  // Leaving the loop means that an error occurred at index.
  for (;;) {
    // Fast path: decode complete chunks directly.
    if (chunkLen == 0) {
      uint32_t n = decodeChunks(
          table,
          ptr + index,
          out + written,
          std::min((inputLen - index) / 4, (maxLength - written) / 3));
      index += n * 4;
      written += n * 3;
      read = index;
      if (written == maxLength)
        return {read, written, false, 0};
    }

    // Step 10.1: Skip ASCII whitespace.
    int val = kInvalid;
    while (index < inputLen && (val = lookup(table, ptr[index])) == kWhitespace)
      ++index;

    // Step 10.2: End of string — handle partial chunk.
    if (index == inputLen) {
      if (chunkLen == 0)
        return {index, written, false, 0};
      if (lastChunkHandling == LastChunkHandling::StopBeforePartial)
        return {read, written, false, 0};
      if (chunkLen == 1 || lastChunkHandling == LastChunkHandling::Strict)
        break;
      // Loose mode: decode the partial chunk. Non-zero padding bits
      // are silently ignored per spec (throwOnExtraBits is false).
      return decodeFinalChunk(
          chunk, chunkLen, lastChunkHandling, out, read, written, index);
    }

    // Step 10.5: Handle padding character '='.
    if (val == kPad) {
      // '=' at chunkLen 0 or 1 is always an error.
      if (chunkLen < 2)
        break;
      // Skip whitespace after first '='.
      index = skipWhitespace(ptr, index + 1, inputLen);
      if (chunkLen == 2) {
        // Need second '=' for chunkLen==2.
        if (index == inputLen) {
          // Incomplete padding at end of input. In stop-before-partial mode,
          // return what we have without error.
          if (lastChunkHandling == LastChunkHandling::StopBeforePartial)
            return {read, written, false, 0};
          break;
        }
        // Non-'=' character after first '=' is always a syntax error.
        if (ptr[index] != '=')
          break;
        // Skip whitespace after second '='.
        index = skipWhitespace(ptr, index + 1, inputLen);
      }
      // Must be at end of string now (trailing garbage is always an error).
      if (index < inputLen)
        break;
      return decodeFinalChunk(
          chunk, chunkLen, lastChunkHandling, out, read, written, index);
    }

    // Step 10.6-10.7: Validate base64 character.
    if (val < 0)
      break;

    // Step 10.8-10.9: Check remaining capacity BEFORE accumulating.
    uint32_t remaining = maxLength - written;
    if ((remaining == 1 && chunkLen == 2) ||
        (remaining == 2 && chunkLen == 3)) {
      return {read, written, false, 0};
    }

    // Step 10.10-10.11: Accumulate character into chunk.
    chunk = (chunk << 6) | val;
    ++chunkLen;
    ++index;

    // Step 10.12: Decode complete 4-character chunk.
    if (chunkLen == 4) {
      storeChunk(chunk, out + written);
      written += 3;
      chunkLen = 0;
      read = index;
      // Step 10.12.5: Exit if we've reached maxLength.
      if (written == maxLength)
        return {read, written, false, 0};
    }
  }
  return {read, written, true, index};
}

/// \return true if any of \p a, \p b or \p c is outside the range of a byte.
inline bool hasInvalidByte(uint8_t, uint8_t, uint8_t) {
  return false;
}
/// \return true if any of \p a, \p b or \p c is outside the range of a byte.
inline bool hasInvalidByte(char16_t a, char16_t b, char16_t c) {
  return (a | b | c) > 0xFF;
}

/// An implementation of the algorithm at
/// https://www.rfc-editor.org/rfc/rfc4648#section-4
template <typename T>
bool base64EncodeImpl(
    llvh::ArrayRef<T> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding) {
  assert(builder.isASCII() && "Base64 output must be an ASCII StringBuilder");
  const size_t strLength = str.size();
  if (strLength == 0)
    return true;

  const char *const chars = useBase64url ? kBase64UrlChars : kBase64Chars;
  const T *p = str.data();
  const T *const end = p + strLength;
  const T *const tripEnd = p + (strLength / 3) * 3;
  char *const outStart = builder.getASCIIPointerForWrite();
  char *out = outStart;

  for (; p < tripEnd; p += 3, out += 4) {
    if (LLVM_UNLIKELY(hasInvalidByte(p[0], p[1], p[2])))
      return false;
    uint32_t v = (p[0] << 16) | (p[1] << 8) | p[2];
    out[0] = chars[v >> 18];
    out[1] = chars[(v >> 12) & 0x3F];
    out[2] = chars[(v >> 6) & 0x3F];
    out[3] = chars[v & 0x3F];
  }

  if (p != end) {
    size_t rem = end - p;
    T b = rem == 2 ? p[1] : 0;
    if (hasInvalidByte(p[0], b, b))
      return false;
    uint32_t v = (p[0] << 16) | (b << 8);
    for (size_t i = 0; i <= rem; ++i)
      *out++ = chars[(v >> (18 - 6 * i)) & 0x3F];
    if (!omitPadding) {
      for (size_t i = rem; i < 3; ++i)
        *out++ = '=';
    }
  }

  builder.advance(static_cast<uint32_t>(out - outStart));
  return true;
}

} // namespace

template <typename T>
bool base64Encode(
    llvh::ArrayRef<T> str,
    StringBuilder &builder,
    bool useBase64url,
    bool omitPadding) {
  if constexpr (std::is_same_v<T, char>) {
    // Share the uint8_t encoder.
    return base64EncodeImpl(
        llvh::ArrayRef<uint8_t>(
            reinterpret_cast<const uint8_t *>(str.data()), str.size()),
        builder,
        useBase64url,
        omitPadding);
  } else {
    return base64EncodeImpl(str, builder, useBase64url, omitPadding);
  }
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
  uint64_t strLength = str.size() - countWhitespace(str);

  uint32_t numPadding = 0;
  if (strLength % 4 == 0) {
    // Check to see if the last character or the last 2 characters are the
    // padding character.
    for (auto it = str.rbegin(); it != str.rend() && numPadding < 2; ++it) {
      if (isWhitespace(*it))
        continue;
      if (*it != '=')
        break;
      numPadding++;
    }
  } else if (strLength % 4 == 1) {
    // If strLength divides by 4 leaving a remainder of 1, then this is for sure
    // not a valid base64 encoded data because there cannot be 3 '=' padding
    // characters.
    return llvh::None;
  } else {
    // Otherwise, the data could be padded with '=' and still be valid. In this
    // case, the padding characters are not included, but we need to process as
    // if they are there.
    uint32_t simulatedPadding = 4 - (strLength % 4);
    strLength += simulatedPadding;
    numPadding += simulatedPadding;
  }

  // This shouldn't overflow because the value is guaranteed to be smaller.
  uint32_t expectedLength = (strLength / 4 * 3) - numPadding;
  if (strLength != 0 && expectedLength == 0) {
    return llvh::None;
  }
  return expectedLength;
}

template OptValue<uint32_t> base64DecodeOutputLength(llvh::ArrayRef<char> str);
template OptValue<uint32_t> base64DecodeOutputLength(
    llvh::ArrayRef<char16_t> str);

template <typename T>
bool base64Decode(llvh::ArrayRef<T> str, StringBuilder &builder) {
  assert(!builder.isASCII() && "Decoded output must be a UTF16 StringBuilder");
  uint32_t capacity = builder.maxLength() - builder.currentLength();
  // FromBase64 does not inspect the input when maxLength is 0.
  if (capacity == 0)
    return std::all_of(str.begin(), str.end(), isWhitespace<T>);
  // The loose mode of FromBase64 accepts the same inputs as the WHATWG
  // forgiving-base64 decode. It stops early once capacity is reached, so
  // capacity must be the exact length from base64DecodeOutputLength().
  auto result = fromBase64Impl(
      str.data(),
      static_cast<uint32_t>(str.size()),
      kBase64DecTable.data(),
      LastChunkHandling::Loose,
      builder.getUTF16PointerForWrite(),
      capacity);
  if (result.error || result.written != capacity)
    return false;
  builder.advance(capacity);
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
  const int8_t *table =
      useBase64url ? kBase64UrlDecTable.data() : kBase64DecTable.data();
  if (input.isASCII()) {
    return fromBase64Impl(
        input.castToCharPtr(),
        input.length(),
        table,
        lastChunkHandling,
        out,
        maxLength);
  }
  return fromBase64Impl(
      input.castToChar16Ptr(),
      input.length(),
      table,
      lastChunkHandling,
      out,
      maxLength);
}

} // namespace vm
} // namespace hermes
