/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "JSLibInternal.h"

#include "hermes/Support/UTF8.h"
#include "hermes/VM/Operations.h"
#include "hermes/VM/SmallXString.h"
#include "hermes/VM/StringView.h"

#include "llvh/ADT/SmallString.h"
#include "llvh/Support/ConvertUTF.h"

namespace hermes {
namespace vm {

using llvh::ConversionResult;
using llvh::UTF32;
using llvh::UTF8;

/// \return true if c is a character that doesn't need to be escaped.
static inline bool noEscape(char16_t c) {
  return (u'A' <= c && c <= u'Z') || (u'a' <= c && c <= u'z') ||
      (u'0' <= c && c <= u'9') || c == u'@' || c == u'*' || c == u'_' ||
      c == u'+' || c == u'-' || c == u'.' || c == '/';
}

/// Uppercase hexadecimal digits for percent-encoding.
static constexpr char kHexDigits[] = "0123456789ABCDEF";

/// \param x must be between 0 and 15 inclusive.
/// \return the result of converting x to a hex character.
static inline char16_t toHexChar(int x) {
  assert(0 <= x && x <= 15 && "toHexChar argument out of bounds");
  return static_cast<char16_t>(kHexDigits[x]);
}

/// Append "%XX" (uppercase hex) for \p byte to \p out.
static inline void appendPercentEncodedByte(
    llvh::SmallVectorImpl<char> &out,
    uint8_t byte) {
  char buf[3] = {'%', kHexDigits[byte >> 4], kHexDigits[byte & 0xf]};
  out.append(buf, buf + 3);
}

/// \return true if c is a valid hex char in the range [0-9a-fA-F].
static inline bool isHexChar(char16_t c) {
  // Convert to lowercase.
  char16_t cLow = c | 32;
  return (u'0' <= c && c <= u'9') || (u'a' <= cLow && cLow <= 'f');
}

/// \param c must be a hex char.
/// \return the result of converting c into a number (result is 8 bits).
static inline int fromHexChar(char16_t c) {
  assert(isHexChar(c) && "fromHexChar argument out of bounds");
  if (u'0' <= c && c <= u'9') {
    return c - u'0';
  }
  // Convert to lowercase.
  c |= 32;
  return c - u'a' + 10;
}

/// Convert the argument to string and escape unicode characters.
CallResult<HermesValue> escape(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto res = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> string;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.string.castAndSetHermesValue<StringPrimitive>(res->getHermesValue());
  auto len = lv.string->getStringLength();
  SmallU16String<32> R{};
  R.reserve(len);

  for (char16_t c : StringPrimitive::createStringView(runtime, lv.string)) {
    if (noEscape(c)) {
      // Just append.
      R.push_back(c);
    } else if (c < 256) {
      // R += "%xy" where xy is the 2 bytes of c.
      R.push_back(u'%');
      R.push_back(toHexChar((c >> 4) & 0xf));
      R.push_back(toHexChar(c & 0xf));
    } else {
      // R += "%uwxyz" where wxyz is the 4 bytes of c.
      R.append(u"%u");
      R.push_back(toHexChar((c >> 12) & 0xf));
      R.push_back(toHexChar((c >> 8) & 0xf));
      R.push_back(toHexChar((c >> 4) & 0xf));
      R.push_back(toHexChar(c & 0xf));
    }
  }

  return StringPrimitive::create(runtime, R);
}

/// Convert the argument to string and unescape unicode characters.
CallResult<HermesValue> unescape(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto res = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> strPrim;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.strPrim.castAndSetHermesValue<StringPrimitive>(res->getHermesValue());
  auto len = lv.strPrim->getStringLength();
  SmallU16String<32> R{};
  R.reserve(len);

  uint32_t k = 0;
  auto str = StringPrimitive::createStringView(runtime, lv.strPrim);
  while (k < len) {
    char16_t c = str[k];
    // Resultant char to append to R.
    char16_t r = c;
    if (c == u'%') {
      // Try to read a hex string instead.
      if (k + 6 <= len && str[k + 1] == u'u' &&
          std::all_of(str.begin() + k + 2, str.begin() + k + 6, isHexChar)) {
        // Long form %uwxyz
        r = (fromHexChar(str[k + 2]) << 12) | (fromHexChar(str[k + 3]) << 8) |
            (fromHexChar(str[k + 4]) << 4) | fromHexChar(str[k + 5]);
        k += 5;
      } else if (
          k + 3 <= len && isHexChar(str[k + 1]) && isHexChar(str[k + 2])) {
        // Short form %xy
        r = (fromHexChar(str[k + 1]) << 4) | fromHexChar(str[k + 2]);
        k += 2;
      }
    }
    R.push_back(r);
    ++k;
  }

  return StringPrimitive::create(runtime, R);
}

/// Bitmask flags for ECMA-262 19.2.6.1.1 URI character sets (ASCII 0..127).
/// Bit 0 (kUriFlagUnescaped): uriUnescaped = A-Z, a-z, 0-9, -_.!~*'() (71).
/// Bit 1 (kUriFlagReservedOrHash): uriReserved = ;/?:@&=+$, plus '#' (11).
static constexpr uint8_t kUriFlagUnescaped = 1u << 0;
static constexpr uint8_t kUriFlagReservedOrHash = 1u << 1;
static constexpr uint8_t kUriMaskEncodeURI =
    kUriFlagUnescaped | kUriFlagReservedOrHash;
static constexpr uint8_t kUriMaskEncodeURIComponent = kUriFlagUnescaped;
static constexpr uint8_t kUriMaskDecodeURIReserved = kUriFlagReservedOrHash;
static constexpr uint8_t kUriMaskEmpty = 0;

/// Lookup table mapping each byte to its ECMA-262 URI character-set bitmask.
/// Entries 128..255 are 0 so indexing by uint8_t is unconditionally in bounds.
static constexpr uint8_t kUriCharFlags[256] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x00..0x0F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x10..0x1F
    0, 1, 0, 2, 2, 0, 2, 1, 1, 1, 1, 2, 2, 1, 1, 2, // 0x20..0x2F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 0, 2, 0, 2, // 0x30..0x3F
    2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, // 0x40..0x4F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, // 0x50..0x5F
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, // 0x60..0x6F
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 1, 0, // 0x70..0x7F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x80..0x8F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0x90..0x9F
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xA0..0xAF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xB0..0xBF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xC0..0xCF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xD0..0xDF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xE0..0xEF
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, // 0xF0..0xFF
};

/// \return true if \p c belongs to the URI character set selected by \p mask.
static inline bool isUriChar(char16_t c, uint8_t mask) {
  return c < 128 && (kUriCharFlags[c] & mask) != 0;
}

/// ES 5.1 15.1.3
/// Encode abstract method, takes a string and URI encodes it.
/// \param unescapedMask bitmask of kUriFlag* indicating characters not to
///   escape.
static CallResult<HermesValue> encode(
    Runtime &runtime,
    Handle<StringPrimitive> strHandle,
    uint8_t unescapedMask) {
  auto str = StringPrimitive::createStringView(runtime, strHandle);
  const size_t strLen = str.length();

  if (LLVM_LIKELY(str.isASCII())) {
    const char *ptr = str.castToCharPtr();
    size_t i = 0;
    while (i < strLen &&
           (kUriCharFlags[static_cast<uint8_t>(ptr[i])] & unescapedMask) != 0) {
      ++i;
    }
    if (i == strLen) {
      return strHandle.getHermesValue();
    }

    // Every character emitted by encode() is strictly 7-bit ASCII.
    llvh::SmallString<64> R;
    R.reserve(strLen + 2);
    R.append(ptr, ptr + i);
    while (i < strLen) {
      uint8_t c = static_cast<uint8_t>(ptr[i]);
      assert(isASCII(c) && "ASCII StringPrimitive must contain 7-bit ASCII");
      appendPercentEncodedByte(R, c);
      ++i;
      size_t runStart = i;
      while (i < strLen &&
             (kUriCharFlags[static_cast<uint8_t>(ptr[i])] & unescapedMask) !=
                 0) {
        ++i;
      }
      if (i > runStart) {
        R.append(ptr + runStart, ptr + i);
      }
    }
    if (LLVM_UNLIKELY(R.size() > StringPrimitive::MAX_STRING_LENGTH)) {
      return runtime.raiseRangeError("String length exceeds limit");
    }
    return StringPrimitive::create(runtime, ASCIIRef(R.data(), R.size()));
  }

  const char16_t *ptr = str.castToChar16Ptr();
  size_t i = 0;
  while (i < strLen && isUriChar(ptr[i], unescapedMask)) {
    ++i;
  }
  if (i == strLen) {
    return strHandle.getHermesValue();
  }

  // Every character emitted by encode() is strictly 7-bit ASCII, even for
  // UTF-16 inputs.
  llvh::SmallString<64> R;
  R.reserve(strLen + 2);
  for (size_t j = 0; j < i; ++j) {
    R.push_back(static_cast<char>(ptr[j]));
  }
  for (; i < strLen; ++i) {
    uint32_t C = ptr[i];
    if (isUriChar(static_cast<char16_t>(C), unescapedMask)) {
      R.push_back(static_cast<char>(C));
    } else {
      if (C >= 0xdc00 && C <= 0xdfff) {
        return runtime.raiseURIError("Malformed encodeURI input");
      }
      // Code point to convert to UTF-8.
      uint32_t V;
      if (C < 0xd800 || C > 0xdbff) {
        V = C;
      } else {
        ++i;
        if (i == strLen) {
          return runtime.raiseURIError("Malformed encodeURI input");
        }
        uint32_t kChar = ptr[i];
        if (kChar < 0xdc00 || kChar > 0xdfff) {
          return runtime.raiseURIError("Malformed encodeURI input");
        }
        V = (((C - 0xd800) << 10) | (kChar - 0xdc00)) + 0x10000;
      }
      if (V <= 0x7f) {
        appendPercentEncodedByte(R, static_cast<uint8_t>(V));
      } else if (V <= 0x7ff) {
        appendPercentEncodedByte(R, static_cast<uint8_t>(0xc0 | (V >> 6)));
        appendPercentEncodedByte(R, static_cast<uint8_t>(0x80 | (V & 0x3f)));
      } else if (V <= 0xffff) {
        appendPercentEncodedByte(R, static_cast<uint8_t>(0xe0 | (V >> 12)));
        appendPercentEncodedByte(
            R, static_cast<uint8_t>(0x80 | ((V >> 6) & 0x3f)));
        appendPercentEncodedByte(R, static_cast<uint8_t>(0x80 | (V & 0x3f)));
      } else {
        appendPercentEncodedByte(R, static_cast<uint8_t>(0xf0 | (V >> 18)));
        appendPercentEncodedByte(
            R, static_cast<uint8_t>(0x80 | ((V >> 12) & 0x3f)));
        appendPercentEncodedByte(
            R, static_cast<uint8_t>(0x80 | ((V >> 6) & 0x3f)));
        appendPercentEncodedByte(R, static_cast<uint8_t>(0x80 | (V & 0x3f)));
      }
    }
  }

  if (LLVM_UNLIKELY(R.size() > StringPrimitive::MAX_STRING_LENGTH)) {
    return runtime.raiseRangeError("String length exceeds limit");
  }
  return StringPrimitive::create(runtime, ASCIIRef(R.data(), R.size()));
}

CallResult<HermesValue> encodeURI(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto strRes = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> strHandle;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.strHandle.castAndSetHermesValue<StringPrimitive>(strRes->getHermesValue());
  return encode(runtime, lv.strHandle, kUriMaskEncodeURI);
}

CallResult<HermesValue> encodeURIComponent(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto strRes = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> strHandle;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.strHandle.castAndSetHermesValue<StringPrimitive>(strRes->getHermesValue());
  return encode(runtime, lv.strHandle, kUriMaskEncodeURIComponent);
}

/// ES 5.1 15.1.3
/// Decode abstract method, takes a string and URI decodes it.
/// \param reservedMask bitmask of kUriFlag* indicating characters not to
///   unescape.
static ExecutionStatus decode(
    Runtime &runtime,
    Handle<StringPrimitive> strHandle,
    uint8_t reservedMask,
    MutableHandle<StringPrimitive> result) {
  auto str = StringPrimitive::createStringView(runtime, strHandle);
  auto strLen = str.length();
  SmallU16String<32> R{};
  R.reserve(strLen);
  for (auto itr = str.begin(), e = str.end(); itr != e;) {
    char16_t C = *itr;
    if (C != u'%') {
      // Regular character, continue.
      R.push_back(C);
    } else {
      auto start = itr;
      if (itr + 2 >= e || !(isHexChar(*(itr + 1)) && isHexChar(*(itr + 2)))) {
        return runtime.raiseURIError("Malformed decodeURI input");
      }
      uint8_t B = (fromHexChar(*(itr + 1)) << 4) | fromHexChar(*(itr + 2));
      itr += 2;
      if ((B & 0x80) == 0) {
        // Most significant bit of B is 0.
        C = B;
        if (!isUriChar(C, reservedMask)) {
          R.push_back(C);
        } else {
          R.insert(R.end(), start, itr + 1);
        }
      } else {
        // Most significant bit of B is 1.
        uint32_t n = 0;
        // Set n to be smallest such that (B << n) & 0x80 is 0.
        // n is set to the number of leading 1s in B.
        for (; n <= 8 && (((B << n) & 0x80) != 0); ++n) {
        }
        if (n == 1 || n > 4) {
          return runtime.raiseURIError("Malformed decodeURI input");
        }
        // Safe because we ensure that n <= 4.
        UTF8 octets[4]{B};
        // Not enough bytes to fill all n octets.
        if ((itr + (3 * (n - 1))) >= e) {
          return runtime.raiseURIError("Malformed decodeURI input");
        }
        // Populate octets.
        for (uint32_t j = 1; j < n; ++j) {
          ++itr;
          if (*itr != u'%' ||
              !(isHexChar(*(itr + 1)) && isHexChar(*(itr + 2)))) {
            return runtime.raiseURIError("Malformed decodeURI input");
          }
          B = (fromHexChar(*(itr + 1)) << 4) | fromHexChar(*(itr + 2));
          if (((B >> 6) & 0x3) != 0x2) {
            // The highest two bits aren't 10.
            return runtime.raiseURIError("Malformed decodeURI input");
          }
          itr += 2;
          octets[j] = B;
        }
        // Code point encoded by the n octets.
        uint32_t V;
        const UTF8 *sourceStart = octets;
        const UTF8 *sourceEnd = octets + n;
        UTF32 *targetStart = &V;
        UTF32 *targetEnd = &V + 1;
        ConversionResult cRes = ConvertUTF8toUTF32(
            &sourceStart,
            sourceEnd,
            &targetStart,
            targetEnd,
            llvh::strictConversion);
        if (cRes != ConversionResult::conversionOK) {
          return runtime.raiseURIError("Malformed decodeURI input");
        }
        if (V < 0x10000) {
          // Safe to cast.
          C = static_cast<char16_t>(V);
          if (!isUriChar(C, reservedMask)) {
            R.push_back(C);
          } else {
            R.insert(R.end(), start, itr + 1);
          }
        } else {
          // V >= 0x10000
          // Notice that L and H are both only 2 byte values,
          // because of they way that they're computed.
          char16_t L = ((V - 0x10000) & 0x3ff) + 0xdc00;
          char16_t H = (((V - 0x10000) >> 10) & 0x3ff) + 0xd800;
          R.push_back(H);
          R.push_back(L);
        }
      }
    }
    ++itr;
  }

  auto finalStr = StringPrimitive::create(runtime, R);
  if (LLVM_UNLIKELY(finalStr == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  result.castAndSetHermesValue<StringPrimitive>(*finalStr);
  return ExecutionStatus::RETURNED;
}

CallResult<HermesValue> decodeURI(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto strRes = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> strHandle;
    PinnedValue<StringPrimitive> resultHandle;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.strHandle.castAndSetHermesValue<StringPrimitive>(strRes->getHermesValue());
  if (decode(
          runtime,
          lv.strHandle,
          kUriMaskDecodeURIReserved,
          MutableHandle<StringPrimitive>{lv.resultHandle}) ==
      ExecutionStatus::EXCEPTION)
    return ExecutionStatus::EXCEPTION;
  return lv.resultHandle.getHermesValue();
}

CallResult<HermesValue> decodeURIComponent(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto strRes = toString_RJS(runtime, args.getArgHandle(0));
  if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  struct : public Locals {
    PinnedValue<StringPrimitive> strHandle;
    PinnedValue<StringPrimitive> resultHandle;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.strHandle.castAndSetHermesValue<StringPrimitive>(strRes->getHermesValue());
  if (decode(
          runtime,
          lv.strHandle,
          kUriMaskEmpty,
          MutableHandle<StringPrimitive>{lv.resultHandle}) ==
      ExecutionStatus::EXCEPTION)
    return ExecutionStatus::EXCEPTION;
  return lv.resultHandle.getHermesValue();
}

} // namespace vm
} // namespace hermes
