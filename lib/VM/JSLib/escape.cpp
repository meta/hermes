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

#include "llvh/Support/ConvertUTF.h"

#include <array>
#include <type_traits>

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

/// \param x must be between 0 and 15 inclusive.
/// \return the result of converting x to a hex character.
static inline char toHexChar(int x) {
  assert(0 <= x && x <= 15 && "toHexChar argument out of bounds");
  return "0123456789ABCDEF"[x];
}

/// Append "%XX", where XX are the hex digits of \p octet, to \p out.
static inline void appendPercentEncoded(
    llvh::SmallVectorImpl<char> &out,
    uint8_t octet) {
  out.append({'%', toHexChar(octet >> 4), toHexChar(octet & 0xf)});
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

/// Sets of characters that the URI functions treat specially. Each set is a
/// bit, so that a mask can select several of them.
enum UriCharFlag : uint8_t {
  /// uriUnescaped in the spec: the characters that are never escaped.
  kUriFlagUnescaped = 1 << 0,
  /// uriReserved in the spec, and '#': encodeURI does not escape these, and
  /// decodeURI does not unescape them.
  kUriFlagReservedOrHash = 1 << 1,
};

/// \return for every character below 256 the UriCharFlag bits of the sets that
///   contain it.
static constexpr std::array<uint8_t, 256> makeUriCharFlags() {
  constexpr const char unescaped[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789"
      "-_.!~*'()";
  constexpr const char reservedOrHash[] = ";/?:@&=+$,#";
  std::array<uint8_t, 256> flags{};
  for (const char *p = unescaped; *p; ++p)
    flags[static_cast<uint8_t>(*p)] = kUriFlagUnescaped;
  for (const char *p = reservedOrHash; *p; ++p)
    flags[static_cast<uint8_t>(*p)] = kUriFlagReservedOrHash;
  return flags;
}

/// The table of makeUriCharFlags().
static constexpr std::array<uint8_t, 256> kUriCharFlags = makeUriCharFlags();

/// \return true if \p c is in a set that \p mask selects.
template <typename CharT>
static inline bool isUriChar(CharT c, uint8_t mask) {
  const uint32_t index = static_cast<std::make_unsigned_t<CharT>>(c);
  return index < kUriCharFlags.size() && (kUriCharFlags[index] & mask) != 0;
}

/// ES 5.1 15.1.3
/// Encode abstract method, takes a string and URI encodes it.
/// \tparam CharT the type of the characters that \p strHandle stores.
/// \param unescapedMask UriCharFlag bits of the characters not to escape.
/// \return the encoded string, which is stored as ASCII. It is \p strHandle
///   itself if that is stored as ASCII and there is nothing to escape.
template <typename CharT>
static CallResult<HermesValue> encode(
    Runtime &runtime,
    Handle<StringPrimitive> strHandle,
    uint8_t unescapedMask) {
  // These point into a GC object, so nothing may allocate one while they are
  // in use.
  llvh::ArrayRef<CharT> str = strHandle->getStringRef<CharT>();
  const CharT *cur = str.begin();
  const CharT *const end = str.end();

  while (cur != end && isUriChar(*cur, unescapedMask))
    ++cur;
  // Do not return a UTF-16 string, even if it contains only ASCII. The result
  // is often added to an ASCII string, which would then become UTF-16.
  if (sizeof(CharT) == 1 && cur == end)
    return strHandle.getHermesValue();

  // The encoded string is always ASCII.
  llvh::SmallVector<char, 64> R;
  R.append(str.begin(), cur);
  // At the start of every iteration, *cur must be escaped.
  while (cur != end) {
    uint32_t cp = *cur++;
    if (cp < 0x80) {
      appendPercentEncoded(R, cp);
    } else {
      if (isHighSurrogate(cp) && cur != end && isLowSurrogate(*cur))
        cp = utf16SurrogatePairToCodePoint(cp, *cur++);
      if (LLVM_UNLIKELY(!isValidCodePoint(cp)))
        return runtime.raiseURIError("Malformed encodeURI input");
      char octets[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
      char *octetsEnd = octets;
      hermes::encodeUTF8(octetsEnd, cp);
      for (const char *octet = octets; octet != octetsEnd; ++octet)
        appendPercentEncoded(R, *octet);
      // Only here can one character become nine. Without this check R could
      // reach the maximum capacity of a SmallVector, which is a fatal error.
      if (LLVM_UNLIKELY(R.size() > StringPrimitive::MAX_STRING_LENGTH))
        return runtime.raiseRangeError("String length exceeds limit");
    }

    const CharT *run = cur;
    while (cur != end && isUriChar(*cur, unescapedMask))
      ++cur;
    if (run != cur)
      R.append(run, cur);
  }
  return StringPrimitive::create(runtime, R);
}

/// Call the template above with the type of the characters in \p strHandle.
static CallResult<HermesValue> encode(
    Runtime &runtime,
    Handle<StringPrimitive> strHandle,
    uint8_t unescapedMask) {
  return strHandle->isASCII()
      ? encode<char>(runtime, strHandle, unescapedMask)
      : encode<char16_t>(runtime, strHandle, unescapedMask);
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
  return encode(
      runtime, lv.strHandle, kUriFlagUnescaped | kUriFlagReservedOrHash);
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
  return encode(runtime, lv.strHandle, kUriFlagUnescaped);
}

/// ES 5.1 15.1.3
/// Decode abstract method, takes a string and URI decodes it.
/// \param reservedMask UriCharFlag bits of the characters not to unescape.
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
          R.push_back(static_cast<char16_t>(V));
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
          kUriFlagReservedOrHash,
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
          /*reservedMask*/ 0,
          MutableHandle<StringPrimitive>{lv.resultHandle}) ==
      ExecutionStatus::EXCEPTION)
    return ExecutionStatus::EXCEPTION;
  return lv.resultHandle.getHermesValue();
}

} // namespace vm
} // namespace hermes
