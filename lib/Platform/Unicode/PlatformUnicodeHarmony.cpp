/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Platform/Unicode/PlatformUnicode.h"

#if HERMES_PLATFORM_UNICODE == HERMES_PLATFORM_UNICODE_HARMONY

#include <unicode/ucol.h>
#include <unicode/udat.h>
#include <unicode/uloc.h>
#include <unicode/unorm2.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>

#include <cstring>
#include <time.h>

namespace hermes {
namespace platform_unicode {

namespace {

bool isLanguage(const char *locale, const char *lang) {
  return strncmp(locale, lang, 2) == 0 &&
      (locale[2] == '\0' || locale[2] == '_' || locale[2] == '-');
}

} // namespace

int localeCompare(
    llvh::ArrayRef<char16_t> left,
    llvh::ArrayRef<char16_t> right) {
  UErrorCode err{U_ZERO_ERROR};
  UCollator *coll = ucol_open(uloc_getDefault(), &err);
  if (U_FAILURE(err)) {
    err = U_ZERO_ERROR;
    coll = ucol_open("", &err);
  }
  assert(U_SUCCESS(err) && "failed to open collator");

  ucol_setAttribute(coll, UCOL_NORMALIZATION_MODE, UCOL_ON, &err);
  assert(U_SUCCESS(err) && "failed to set collator attribute");

  auto result = ucol_strcoll(
      coll,
      (const UChar *)left.data(),
      left.size(),
      (const UChar *)right.data(),
      right.size());

  ucol_close(coll);

  switch (result) {
    case UCOL_LESS:
      return -1;
    case UCOL_EQUAL:
      return 0;
    case UCOL_GREATER:
      return 1;
  }
  llvm_unreachable("Invalid result from ucol_strcoll");
}

void dateFormat(
    double unixtimeMs,
    bool formatDate,
    bool formatTime,
    llvh::SmallVectorImpl<char16_t> &buf) {
  UDateFormatStyle dateStyle = formatDate ? UDAT_MEDIUM : UDAT_NONE;
  UDateFormatStyle timeStyle = formatTime ? UDAT_MEDIUM : UDAT_NONE;

  UErrorCode err{U_ZERO_ERROR};

  // Use nullptr for timezone to let ICU use the default (device) timezone
  auto *df = udat_open(
      timeStyle,
      dateStyle,
      uloc_getDefault(),
      nullptr, -1,  // Use default timezone
      nullptr,
      0,
      &err);
  if (!df) {
    return;
  }

  const int INITIAL_SIZE = 128;
  buf.resize(INITIAL_SIZE);
  err = U_ZERO_ERROR;
  int length =
      udat_format(df, unixtimeMs, (UChar *)buf.begin(), INITIAL_SIZE, 0, &err);
  if (length > INITIAL_SIZE) {
    buf.resize(length + 1);
    err = U_ZERO_ERROR;
    udat_format(df, unixtimeMs, (UChar *)buf.begin(), length, 0, &err);
    buf.resize(length);
  } else {
    buf.resize(length);
  }

  udat_close(df);
}

void convertToCase(
    llvh::SmallVectorImpl<char16_t> &buf,
    CaseConversion targetCase,
    bool useCurrentLocale) {
  if (!useCurrentLocale) {
    // Mixed ASCII + non-ASCII string. Pre-convert ASCII characters before
    // calling ICU, to work around HarmonyOS system ICU u_strToLower skipping
    // ASCII characters after CJK in mixed strings.
    if (targetCase == CaseConversion::ToUpper) {
      for (auto &c : buf) {
        if ('a' <= c && c <= 'z') {
          c &= ~char16_t(0x20);
        }
      }
    } else {
      for (auto &c : buf) {
        if ('A' <= c && c <= 'Z') {
          c |= char16_t(0x20);
        }
      }
    }
  }

  const UChar *src = (const UChar *)buf.data();
  auto srcLen = buf.size();

  auto converter =
      targetCase == CaseConversion::ToUpper ? u_strToUpper : u_strToLower;
  const char *locale = useCurrentLocale ? uloc_getDefault() : "";

  llvh::SmallVector<char16_t, 64> dest{};
  dest.resize(srcLen);
  UErrorCode err = U_ZERO_ERROR;
  size_t resultLen =
      converter((UChar *)dest.begin(), srcLen, src, srcLen, locale, &err);
  dest.resize(resultLen);

  if (LLVM_UNLIKELY(resultLen > srcLen)) {
    err = U_ZERO_ERROR;
    converter((UChar *)dest.begin(), resultLen, src, srcLen, locale, &err);
  }
  buf = dest;
}

bool localeAffectsCasing() {
  const char *locale = uloc_getDefault();
  if (!locale) {
    return false;
  }
  return isLanguage(locale, "tr") || isLanguage(locale, "az") ||
      isLanguage(locale, "lt");
}

void normalize(llvh::SmallVectorImpl<char16_t> &buf, NormalizationForm form) {
  const UChar *src = (const UChar *)buf.data();
  auto srcLen = buf.size();
  UErrorCode err = U_ZERO_ERROR;

  const UNormalizer2 *norm = nullptr;
  switch (form) {
    case NormalizationForm::C:
      norm = unorm2_getNFCInstance(&err);
      break;
    case NormalizationForm::D:
      norm = unorm2_getNFDInstance(&err);
      break;
    case NormalizationForm::KC:
      norm = unorm2_getNFKCInstance(&err);
      break;
    case NormalizationForm::KD:
      norm = unorm2_getNFKDInstance(&err);
      break;
  }
  assert(U_SUCCESS(err) && norm && "Failed to get Normalizer instance");

  llvh::SmallVector<char16_t, 64> dest{};
  dest.resize(srcLen);
  err = U_ZERO_ERROR;
  size_t resultLen =
      unorm2_normalize(norm, src, srcLen, (UChar *)dest.begin(), srcLen, &err);
  dest.resize(resultLen);

  if (LLVM_UNLIKELY(resultLen > srcLen)) {
    err = U_ZERO_ERROR;
    unorm2_normalize(norm, src, srcLen, (UChar *)dest.begin(), resultLen, &err);
  }

  buf = dest;
}

} // namespace platform_unicode
} // namespace hermes

#endif // HERMES_PLATFORM_UNICODE_HARMONY
