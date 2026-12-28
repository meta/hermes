/*
 * Copyright (c) Huawei Technologies Co., Ltd. 2024.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Platform/Intl/BCP47Parser.h"
#include "hermes/Platform/Intl/PlatformIntl.h"

#include <unicode/ucal.h>
#include <unicode/ucol.h>
#include <unicode/udat.h>
#include <unicode/ufieldpositer.h>
#include <unicode/unum.h>
#include <unicode/uloc.h>
#include <unicode/ustring.h>
#include <unicode/utypes.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

using namespace ::hermes;

namespace hermes {
namespace platform_intl {

namespace {

// Helper: Convert std::u16string to ICU UChar*
const UChar* toUChar(const std::u16string& str) {
  return reinterpret_cast<const UChar*>(str.c_str());
}

// Helper: Convert ICU UChar* to std::u16string
std::u16string fromUChar(const UChar* ustr, int32_t length) {
  return std::u16string(reinterpret_cast<const char16_t*>(ustr), length);
}

// Helper: Convert BCP47 locale (e.g., "en-US") to ICU locale ID (e.g., "en_US")
std::string bcp47ToICULocale(const std::u16string& bcp47) {
  std::string result;
  for (char16_t c : bcp47) {
    if (c == u'-') {
      result += '_';
    } else if (c < 128) {
      result += static_cast<char>(c);
    } else {
      result += '?';
    }
  }
  return result;
}

// Helper: Convert ICU locale ID to BCP47 locale
std::u16string icuLocaleToBCP47(const char* icuLocale) {
  std::u16string result;
  for (const char* p = icuLocale; *p; ++p) {
    if (*p == '_') {
      result += u'-';
    } else {
      result += static_cast<char16_t>(*p);
    }
  }
  return result;
}

// Helper: Get default locale
std::u16string getDefaultLocale() {
  const char* testLocale = std::getenv("_HERMES_TEST_LOCALE");
  if (testLocale) {
    return icuLocaleToBCP47(testLocale);
  }
  const char* def = uloc_getDefault();
  if (def) {
    return icuLocaleToBCP47(def);
  }
  return u"en-US";
}

// Helper: Get available locales
const std::vector<std::u16string>& getAvailableLocales() {
  static const std::vector<std::u16string>* availableLocales = [] {
    auto* vec = new std::vector<std::u16string>();
    UErrorCode status = U_ZERO_ERROR;
    UEnumeration* en = uloc_openAvailableByType(ULOC_AVAILABLE_DEFAULT, &status);
    if (U_SUCCESS(status) && en) {
      int32_t len;
      const char* locale;
      while ((locale = uenum_next(en, &len, &status)) != nullptr && U_SUCCESS(status)) {
        vec->push_back(icuLocaleToBCP47(locale));
      }
      uenum_close(en);
    }
    return vec;
  }();
  return *availableLocales;
}

// Helper: Canonicalize locale list
vm::CallResult<std::vector<std::u16string>> canonicalizeLocaleList(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales) {
  std::vector<std::u16string> seen;
  for (const auto& locale : locales) {
    auto parsedOpt = ParsedLocaleIdentifier::parse(locale);
    if (!parsedOpt) {
      return runtime.raiseRangeError(
          vm::TwineChar16("Invalid language tag: ") +
          vm::TwineChar16(locale.c_str()));
    }
    auto canonicalizedTag = parsedOpt->canonicalize();
    if (std::find(seen.begin(), seen.end(), canonicalizedTag) == seen.end()) {
      seen.push_back(std::move(canonicalizedTag));
    }
  }
  return seen;
}

// Helper: Resolve locale
std::u16string resolveLocale(
    const std::vector<std::u16string>& requestedLocales) {
  for (const auto& locale : requestedLocales) {
    std::string icuLocale = bcp47ToICULocale(locale);
    char result[ULOC_FULLNAME_CAPACITY];
    UErrorCode status = U_ZERO_ERROR;
    int32_t len = uloc_canonicalize(icuLocale.c_str(), result, sizeof(result), &status);
    if (U_SUCCESS(status) && len > 0) {
      return icuLocaleToBCP47(result);
    }
  }
  return getDefaultLocale();
}

} // namespace

// getCanonicalLocales
vm::CallResult<std::vector<std::u16string>> getCanonicalLocales(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales) {
  return canonicalizeLocaleList(runtime, locales);
}

// toLocaleLowerCase
vm::CallResult<std::u16string> toLocaleLowerCase(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const std::u16string& str) {
  std::u16string locale = locales.empty() ? getDefaultLocale() : locales[0];
  std::string icuLocale = bcp47ToICULocale(locale);
  
  int32_t srcLen = static_cast<int32_t>(str.size());
  int32_t destLen = srcLen * 2;
  std::vector<UChar> dest(destLen);
  
  UErrorCode status = U_ZERO_ERROR;
  int32_t resultLen = u_strToLower(
      dest.data(), destLen, toUChar(str), srcLen, icuLocale.c_str(), &status);
  
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    dest.resize(resultLen);
    status = U_ZERO_ERROR;
    resultLen = u_strToLower(
        dest.data(), resultLen, toUChar(str), srcLen, icuLocale.c_str(), &status);
  }
  
  if (U_FAILURE(status)) {
    return runtime.raiseRangeError("toLocaleLowerCase failed");
  }
  
  return fromUChar(dest.data(), resultLen);
}

// toLocaleUpperCase
vm::CallResult<std::u16string> toLocaleUpperCase(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const std::u16string& str) {
  std::u16string locale = locales.empty() ? getDefaultLocale() : locales[0];
  std::string icuLocale = bcp47ToICULocale(locale);
  
  int32_t srcLen = static_cast<int32_t>(str.size());
  int32_t destLen = srcLen * 2;
  std::vector<UChar> dest(destLen);
  
  UErrorCode status = U_ZERO_ERROR;
  int32_t resultLen = u_strToUpper(
      dest.data(), destLen, toUChar(str), srcLen, icuLocale.c_str(), &status);
  
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    dest.resize(resultLen);
    status = U_ZERO_ERROR;
    resultLen = u_strToUpper(
        dest.data(), resultLen, toUChar(str), srcLen, icuLocale.c_str(), &status);
  }
  
  if (U_FAILURE(status)) {
    return runtime.raiseRangeError("toLocaleUpperCase failed");
  }
  
  return fromUChar(dest.data(), resultLen);
}

// Collator implementation
namespace {
struct CollatorHarmony : Collator {
  CollatorHarmony() = default;
  ~CollatorHarmony() {
    if (collator) {
      ucol_close(collator);
    }
  }
  UCollator* collator = nullptr;
  std::u16string locale;
  std::u16string usage = u"sort";
  std::u16string sensitivity = u"variant";
  std::u16string caseFirst = u"false";
  bool numeric = false;
  bool ignorePunctuation = false;
};
} // namespace

Collator::Collator() = default;
Collator::~Collator() = default;

vm::CallResult<std::vector<std::u16string>> Collator::supportedLocalesOf(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  const auto& available = getAvailableLocales();
  std::vector<std::u16string> supported;
  
  for (const auto& locale : *canonicalLocales) {
    if (std::find(available.begin(), available.end(), locale) != available.end()) {
      supported.push_back(locale);
    }
  }
  
  return supported;
}

vm::CallResult<std::unique_ptr<Collator>> Collator::create(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  auto instance = std::make_unique<CollatorHarmony>();
  instance->locale = resolveLocale(*canonicalLocales);
  std::string icuLocale = bcp47ToICULocale(instance->locale);
  
  UErrorCode status = U_ZERO_ERROR;
  instance->collator = ucol_open(icuLocale.c_str(), &status);
  
  if (U_FAILURE(status)) {
    return runtime.raiseRangeError("Failed to create collator");
  }
  
  // Parse options
  auto usageIt = options.find(u"usage");
  if (usageIt != options.end() && usageIt->second.isString()) {
    instance->usage = usageIt->second.getString();
  }
  
  auto sensitivityIt = options.find(u"sensitivity");
  if (sensitivityIt != options.end() && sensitivityIt->second.isString()) {
    instance->sensitivity = sensitivityIt->second.getString();
  }
  
  auto numericIt = options.find(u"numeric");
  if (numericIt != options.end() && numericIt->second.isBool()) {
    instance->numeric = numericIt->second.getBool();
  }
  
  auto caseFirstIt = options.find(u"caseFirst");
  if (caseFirstIt != options.end() && caseFirstIt->second.isString()) {
    instance->caseFirst = caseFirstIt->second.getString();
  }

  auto ignorePunctIt = options.find(u"ignorePunctuation");
  if (ignorePunctIt != options.end() && ignorePunctIt->second.isBool()) {
    instance->ignorePunctuation = ignorePunctIt->second.getBool();
  }

  // Configure collator
  status = U_ZERO_ERROR;
  
  if (instance->numeric) {
    ucol_setAttribute(instance->collator, UCOL_NUMERIC_COLLATION, UCOL_ON, &status);
  }
  
  if (instance->sensitivity == u"base") {
    ucol_setAttribute(instance->collator, UCOL_STRENGTH, UCOL_PRIMARY, &status);
  } else if (instance->sensitivity == u"accent") {
    ucol_setAttribute(instance->collator, UCOL_STRENGTH, UCOL_SECONDARY, &status);
  } else if (instance->sensitivity == u"case") {
    ucol_setAttribute(instance->collator, UCOL_STRENGTH, UCOL_TERTIARY, &status);
    ucol_setAttribute(instance->collator, UCOL_CASE_LEVEL, UCOL_ON, &status);
  } else { // variant
    ucol_setAttribute(instance->collator, UCOL_STRENGTH, UCOL_TERTIARY, &status);
  }
  
  if (instance->caseFirst == u"upper") {
    ucol_setAttribute(instance->collator, UCOL_CASE_FIRST, UCOL_UPPER_FIRST, &status);
  } else if (instance->caseFirst == u"lower") {
    ucol_setAttribute(instance->collator, UCOL_CASE_FIRST, UCOL_LOWER_FIRST, &status);
  }

  if (instance->ignorePunctuation) {
    ucol_setAttribute(instance->collator, UCOL_ALTERNATE_HANDLING, UCOL_SHIFTED, &status);
  }
  
  if (U_FAILURE(status)) {
    ucol_close(instance->collator);
    instance->collator = nullptr;
    return runtime.raiseRangeError("Failed to configure collator");
  }
  
  return instance;
}

Options Collator::resolvedOptions() noexcept {
  auto* self = static_cast<CollatorHarmony*>(this);
  Options opts;
  opts.emplace(u"locale", Option(self->locale));
  opts.emplace(u"usage", Option(self->usage));
  opts.emplace(u"sensitivity", Option(self->sensitivity));
  opts.emplace(u"numeric", Option(self->numeric));
  opts.emplace(u"caseFirst", Option(self->caseFirst));
  opts.emplace(u"ignorePunctuation", Option(self->ignorePunctuation));
  return opts;
}

double Collator::compare(
    const std::u16string& x,
    const std::u16string& y) noexcept {
  auto* self = static_cast<CollatorHarmony*>(this);
  if (!self->collator) {
    return static_cast<double>(x.compare(y));
  }
  
  UCollationResult result = ucol_strcoll(
      self->collator,
      toUChar(x), static_cast<int32_t>(x.size()),
      toUChar(y), static_cast<int32_t>(y.size()));
  
  return static_cast<double>(result);
}

// DateTimeFormat implementation
namespace {
struct DateTimeFormatHarmony : DateTimeFormat {
  DateTimeFormatHarmony() = default;
  ~DateTimeFormatHarmony() {
    if (formatter) {
      udat_close(formatter);
    }
  }
  UDateFormat* formatter = nullptr;
  std::u16string locale;
  std::u16string calendar = u"gregory";
  std::u16string numberingSystem = u"latn";
  std::u16string timeZone;
  std::u16string year;
  std::u16string month;
  std::u16string day;
  std::u16string weekday;
  std::u16string hour;
  std::u16string minute;
  std::u16string second;
  std::u16string era;
  std::u16string dateStyle;
  std::u16string timeStyle;
  bool hour12 = false;
  bool hasHour12 = false;
};

// Map dateStyle/timeStyle string to ICU UDateFormatStyle
static UDateFormatStyle styleToICU(const std::u16string& style) {
  if (style == u"full") return UDAT_FULL;
  if (style == u"long") return UDAT_LONG;
  if (style == u"medium") return UDAT_MEDIUM;
  if (style == u"short") return UDAT_SHORT;
  return UDAT_NONE;
}

// Field type names for date format parts
static const char* dateFieldToTypeName(int32_t field) {
  switch (field) {
    case UDAT_ERA_FIELD: return "era";
    case UDAT_YEAR_FIELD: return "year";
    case UDAT_MONTH_FIELD: return "month";
    case UDAT_DATE_FIELD: return "day";
    case UDAT_HOUR_OF_DAY0_FIELD:
    case UDAT_HOUR1_FIELD: return "hour";
    case UDAT_MINUTE_FIELD: return "minute";
    case UDAT_SECOND_FIELD: return "second";
    case UDAT_DAY_OF_WEEK_FIELD: return "weekday";
    case UDAT_AM_PM_FIELD: return "dayPeriod";
    default: return "literal";
  }
}

// Helper: Fix ICU UDAT_SHORT pattern to match ECMA-402 option values.
// UDAT_SHORT often uses 2-digit year (yy) and 2-digit month/day (MM/dd),
// but ECMA-402 "numeric" should produce 4-digit year and 1-digit month/day.
static std::u16string fixShortPattern(
    const std::u16string& pattern,
    const std::u16string& yearOpt,
    const std::u16string& monthOpt,
    const std::u16string& dayOpt) {
  std::u16string result;
  result.reserve(pattern.size() + 4);
  bool inQuote = false;
  for (size_t i = 0; i < pattern.size(); ++i) {
    char16_t c = pattern[i];
    if (c == u'\'') {
      inQuote = !inQuote;
      result += c;
      continue;
    }
    if (inQuote) {
      result += c;
      continue;
    }
    // Handle pattern letter runs (y, M, d only — not H/h/m/s)
    if (c == u'y' || c == u'M' || c == u'd') {
      size_t count = 1;
      while (i + count < pattern.size() && pattern[i + count] == c) {
        ++count;
      }
      size_t target = count;
      if (c == u'y') {
        if ((yearOpt.empty() || yearOpt == u"numeric") && count < 4) {
          target = 4;
        }
      } else if (c == u'M') {
        if ((monthOpt.empty() || monthOpt == u"numeric") && count == 2) {
          target = 1;
        }
      } else if (c == u'd') {
        if ((dayOpt.empty() || dayOpt == u"numeric") && count == 2) {
          target = 1;
        }
      }
      for (size_t j = 0; j < target; ++j) {
        result += c;
      }
      i += count - 1;
    } else {
      result += c;
    }
  }
  return result;
}

// Helper: Apply fixShortPattern to a formatter if date style matches.
static void applyPatternFix(
    UDateFormat* formatter,
    const std::u16string& yearOpt,
    const std::u16string& monthOpt,
    const std::u16string& dayOpt,
    UDateFormatStyle dateStyleICU) {
  if (dateStyleICU != UDAT_SHORT && dateStyleICU != UDAT_LONG &&
      dateStyleICU != UDAT_MEDIUM) {
    return;
  }
  UErrorCode status = U_ZERO_ERROR;
  UChar patternBuf[256];
  int32_t patternLen = udat_toPattern(formatter, false, patternBuf, 256, &status);
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    return;  // Pattern too long, skip fix
  }
  if (!U_SUCCESS(status) || patternLen <= 0) {
    return;
  }
  std::u16string origPattern = fromUChar(patternBuf, patternLen);
  std::u16string fixedPattern = fixShortPattern(origPattern, yearOpt, monthOpt, dayOpt);
  if (fixedPattern != origPattern) {
    udat_applyPattern(formatter, false,
        toUChar(fixedPattern),
        static_cast<int32_t>(fixedPattern.size()));
  }
}

// Helper: Get device default timezone as u16string.
static std::u16string getDefaultTimeZone() {
  UErrorCode status = U_ZERO_ERROR;
  UChar tzBuf[128];
  int32_t tzLen = ucal_getDefaultTimeZone(tzBuf, 128, &status);
  if (U_SUCCESS(status) && tzLen > 0) {
    return fromUChar(tzBuf, tzLen);
  }
  return u"UTC";
}

// Helper: Resolve calendar type from locale using uloc_getKeywordValue.
static std::u16string resolveCalendar(const char* icuLocale) {
  char buf[64] = {0};
  UErrorCode status = U_ZERO_ERROR;
  int32_t len = uloc_getKeywordValue(icuLocale, "calendar", buf, sizeof(buf), &status);
  if (U_SUCCESS(status) && len > 0) {
    std::u16string result;
    for (int i = 0; i < len; ++i) {
      result.push_back(static_cast<char16_t>(buf[i]));
    }
    return result;
  }
  return u"gregory";  // ECMA-402 default
}

// Helper: Resolve numbering system from locale using uloc_getKeywordValue.
static std::u16string resolveNumberingSystem(const char* icuLocale) {
  char buf[64] = {0};
  UErrorCode status = U_ZERO_ERROR;
  int32_t len = uloc_getKeywordValue(icuLocale, "numbers", buf, sizeof(buf), &status);
  if (U_SUCCESS(status) && len > 0) {
    std::u16string result;
    for (int i = 0; i < len; ++i) {
      result.push_back(static_cast<char16_t>(buf[i]));
    }
    return result;
  }
  return u"latn";  // ECMA-402 default
}
} // namespace

DateTimeFormat::DateTimeFormat() = default;
DateTimeFormat::~DateTimeFormat() = default;

vm::CallResult<std::vector<std::u16string>> DateTimeFormat::supportedLocalesOf(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  const auto& available = getAvailableLocales();
  std::vector<std::u16string> supported;
  
  for (const auto& locale : *canonicalLocales) {
    if (std::find(available.begin(), available.end(), locale) != available.end()) {
      supported.push_back(locale);
    }
  }
  
  return supported;
}

vm::CallResult<std::unique_ptr<DateTimeFormat>> DateTimeFormat::create(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  auto instance = std::make_unique<DateTimeFormatHarmony>();
  instance->locale = resolveLocale(*canonicalLocales);
  std::string icuLocale = bcp47ToICULocale(instance->locale);
  
  // Parse options and build pattern
  std::u16string pattern;
  
  // Helper function to get option value
  auto getOption = [&options](const std::u16string& key) -> std::u16string {
    auto it = options.find(key);
    if (it != options.end() && it->second.isString()) {
      return it->second.getString();
    }
    return u"";
  };
  
  auto year = getOption(u"year");
  auto month = getOption(u"month");
  auto day = getOption(u"day");
  auto weekday = getOption(u"weekday");
  auto hour = getOption(u"hour");
  auto minute = getOption(u"minute");
  auto second = getOption(u"second");
  auto era = getOption(u"era");
  auto dateStyleOpt = getOption(u"dateStyle");
  auto timeStyleOpt = getOption(u"timeStyle");

  // Check hour12 option
  auto hour12It = options.find(u"hour12");
  if (hour12It != options.end() && hour12It->second.isBool()) {
    instance->hasHour12 = true;
    instance->hour12 = hour12It->second.getBool();
  }

  instance->dateStyle = dateStyleOpt;
  instance->timeStyle = timeStyleOpt;

  // If dateStyle or timeStyle is specified, use ICU style-based formatting
  if (!dateStyleOpt.empty() || !timeStyleOpt.empty()) {
    UDateFormatStyle dateStyleICU = dateStyleOpt.empty() ? UDAT_NONE : styleToICU(dateStyleOpt);
    UDateFormatStyle timeStyleICU = timeStyleOpt.empty() ? UDAT_NONE : styleToICU(timeStyleOpt);

    // Store resolved options
    instance->year = year;
    instance->month = month;
    instance->day = day;
    instance->weekday = weekday;
    instance->hour = hour;
    instance->minute = minute;
    instance->second = second;
    instance->era = era;

    // Get default time zone (single call, reused below)
    instance->timeZone = getDefaultTimeZone();

    // Resolve calendar and numberingSystem from locale
    instance->calendar = resolveCalendar(icuLocale.c_str());
    instance->numberingSystem = resolveNumberingSystem(icuLocale.c_str());

    // Apply hour12 setting via locale keyword
    if (instance->hasHour12) {
      icuLocale += instance->hour12 ? "@hours=h12" : "@hours=h23";
    }

    UErrorCode status = U_ZERO_ERROR;
    instance->formatter = udat_open(
        timeStyleICU, dateStyleICU,
        icuLocale.c_str(),
        nullptr, -1,
        nullptr, 0, &status);

    if (U_FAILURE(status)) {
      return runtime.raiseRangeError("Failed to create date formatter");
    }

    // Fix pattern for UDAT_SHORT to match ECMA-402 "numeric" defaults
    applyPatternFix(instance->formatter, year, month, day, dateStyleICU);

    return instance;
  }

  // Individual options path (no dateStyle/timeStyle specified)
  // ECMA-402: when no options are specified at all, default to
  // year/month/day = "numeric" (same as Date.prototype.toLocaleDateString).
  // The Hermes JS layer only sets these defaults for toLocaleString/etc,
  // not for Intl.DateTimeFormat constructor, so we handle it here.
  bool hasDateOpts = !year.empty() || !month.empty() || !day.empty() || !weekday.empty() || !era.empty();
  bool hasTimeOpts = !hour.empty() || !minute.empty() || !second.empty();
  if (!hasDateOpts && !hasTimeOpts) {
    year = u"numeric";
    month = u"numeric";
    day = u"numeric";
    hasDateOpts = true;
  }

  // Store resolved options
  instance->year = year;
  instance->month = month;
  instance->day = day;
  instance->weekday = weekday;
  instance->hour = hour;
  instance->minute = minute;
  instance->second = second;
  instance->era = era;

  // Determine ICU date style based on options:
  // - UDAT_FULL when weekday is specified (includes weekday + long month)
  // - UDAT_LONG when month is "long" (no weekday)
  // - UDAT_MEDIUM when month is "short"
  // - UDAT_SHORT otherwise (numeric, compact format)
  UDateFormatStyle dateStyleICU = UDAT_NONE;
  if (hasDateOpts) {
    if (!weekday.empty()) {
      dateStyleICU = UDAT_FULL;
    } else if (month == u"long") {
      dateStyleICU = UDAT_LONG;
    } else if (month == u"short") {
      dateStyleICU = UDAT_MEDIUM;
    } else {
      dateStyleICU = UDAT_SHORT;
    }
  }

  // Determine ICU time style: UDAT_SHORT for compact format
  UDateFormatStyle timeStyleICU = hasTimeOpts ? UDAT_SHORT : UDAT_NONE;

  // Handle hour cycle:
  // When hour12 is explicitly set, use it.
  // When hour12 is not set, query ICU's default hour cycle for the locale
  // and override to 24h if ICU defaults to 12h but ECMA-402 expects 24h.
  // ECMA-402 expects 12h only for English locales (en-US, en-AU, etc.),
  // all other locales default to 24h in browser implementations.
  if (instance->hasHour12) {
    icuLocale += instance->hour12 ? "@hours=h12" : "@hours=h23";
  } else if (hasTimeOpts) {
    bool isEnglish = (icuLocale.size() >= 2 && icuLocale[0] == 'e' && icuLocale[1] == 'n');
    if (!isEnglish) {
      icuLocale += "@hours=h23";
    }
  }

  // Use nullptr for timezone to let ICU use the default (device) timezone
  UErrorCode status = U_ZERO_ERROR;
  instance->formatter = udat_open(
      timeStyleICU, dateStyleICU,
      icuLocale.c_str(),
      nullptr, -1,
      nullptr, 0, &status);

  if (U_FAILURE(status)) {
    return runtime.raiseRangeError("Failed to create date formatter");
  }

  // Fix the pattern to match ECMA-402 option values
  applyPatternFix(instance->formatter, year, month, day, dateStyleICU);

  // Get default time zone and resolve calendar/numberingSystem (single pass)
  instance->timeZone = getDefaultTimeZone();
  instance->calendar = resolveCalendar(icuLocale.c_str());
  instance->numberingSystem = resolveNumberingSystem(icuLocale.c_str());

  return instance;
}

Options DateTimeFormat::resolvedOptions() noexcept {
  auto* self = static_cast<DateTimeFormatHarmony*>(this);
  Options opts;
  opts.emplace(u"locale", Option(self->locale));
  opts.emplace(u"calendar", Option(self->calendar));
  opts.emplace(u"numberingSystem", Option(self->numberingSystem));
  opts.emplace(u"timeZone", Option(self->timeZone));
  if (!self->year.empty()) opts.emplace(u"year", Option(self->year));
  if (!self->month.empty()) opts.emplace(u"month", Option(self->month));
  if (!self->day.empty()) opts.emplace(u"day", Option(self->day));
  if (!self->weekday.empty()) opts.emplace(u"weekday", Option(self->weekday));
  if (!self->hour.empty()) opts.emplace(u"hour", Option(self->hour));
  if (!self->minute.empty()) opts.emplace(u"minute", Option(self->minute));
  if (!self->second.empty()) opts.emplace(u"second", Option(self->second));
  if (!self->era.empty()) opts.emplace(u"era", Option(self->era));
  return opts;
}

std::u16string DateTimeFormat::format(double jsTimeValue) noexcept {
  auto* self = static_cast<DateTimeFormatHarmony*>(this);
  if (!self->formatter) {
    return u"";
  }
  
  UErrorCode status = U_ZERO_ERROR;
  int32_t resultLen = 64;
  std::vector<UChar> result(resultLen);
  
  UDate udate = static_cast<UDate>(jsTimeValue);
  int32_t len = udat_format(self->formatter, udate, result.data(), resultLen, nullptr, &status);
  
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    result.resize(len);
    status = U_ZERO_ERROR;
    len = udat_format(self->formatter, udate, result.data(), len, nullptr, &status);
  }
  
  if (U_FAILURE(status)) {
    return u"";
  }
  
  return fromUChar(result.data(), len);
}

std::vector<Part> DateTimeFormat::formatToParts(double jsTimeValue) noexcept {
  auto* self = static_cast<DateTimeFormatHarmony*>(this);
  std::vector<Part> parts;
  if (!self->formatter) {
    Part part;
    part[u"type"] = u"literal";
    part[u"value"] = u"";
    parts.push_back(std::move(part));
    return parts;
  }

  UErrorCode status = U_ZERO_ERROR;
  UFieldPositionIterator* fpositer = ufieldpositer_open(&status);
  if (U_FAILURE(status) || !fpositer) {
    // Fallback: return single literal part
    Part part;
    part[u"type"] = u"literal";
    part[u"value"] = format(jsTimeValue);
    parts.push_back(std::move(part));
    return parts;
  }

  // Format with field position iterator
  int32_t resultLen = 64;
  std::vector<UChar> result(resultLen);

  UDate udate = static_cast<UDate>(jsTimeValue);
  status = U_ZERO_ERROR;
  int32_t len = udat_formatForFields(self->formatter, udate, result.data(), resultLen,
                             fpositer, &status);

  if (status == U_BUFFER_OVERFLOW_ERROR) {
    result.resize(len);
    status = U_ZERO_ERROR;
    len = udat_formatForFields(self->formatter, udate, result.data(), len,
                               fpositer, &status);
  }

  if (U_FAILURE(status)) {
    ufieldpositer_close(fpositer);
    Part part;
    part[u"type"] = u"literal";
    part[u"value"] = u"";
    parts.push_back(std::move(part));
    return parts;
  }

  // Iterate over field positions
  int32_t field = 0;
  int32_t begin = 0;
  int32_t end = 0;
  int32_t prevEnd = 0;
  std::u16string formattedStr = fromUChar(result.data(), len);

  while (1) {
    field = ufieldpositer_next(fpositer, &begin, &end);
    if (field < 0) break;

    // Add literal part between previous field and this field
    if (begin > prevEnd) {
      Part literalPart;
      literalPart[u"type"] = u"literal";
      literalPart[u"value"] = formattedStr.substr(prevEnd, begin - prevEnd);
      parts.push_back(std::move(literalPart));
    }

    // Add field part
    Part fieldPart;
    fieldPart[u"type"] = std::u16string();
    const char* typeName = dateFieldToTypeName(field);
    for (const char* p = typeName; *p; ++p) {
      fieldPart[u"type"].push_back(static_cast<char16_t>(*p));
    }
    fieldPart[u"value"] = formattedStr.substr(begin, end - begin);
    parts.push_back(std::move(fieldPart));

    prevEnd = end;
  }

  // Add trailing literal
  if (prevEnd < len) {
    Part literalPart;
    literalPart[u"type"] = u"literal";
    literalPart[u"value"] = formattedStr.substr(prevEnd, len - prevEnd);
    parts.push_back(std::move(literalPart));
  }

  // If no parts were added, return the whole string as literal
  if (parts.empty()) {
    Part part;
    part[u"type"] = u"literal";
    part[u"value"] = formattedStr;
    parts.push_back(std::move(part));
  }

  ufieldpositer_close(fpositer);
  return parts;
}

// NumberFormat implementation
namespace {
struct NumberFormatHarmony : NumberFormat {
  NumberFormatHarmony() = default;
  ~NumberFormatHarmony() {
    if (formatter) {
      unum_close(formatter);
    }
  }
  UNumberFormat* formatter = nullptr;
  std::u16string locale;
  std::u16string numberingSystem = u"latn";
  std::u16string style = u"decimal";
  std::u16string currency;
  int32_t minimumFractionDigits = -1;
  int32_t maximumFractionDigits = -1;
  int32_t minimumSignificantDigits = -1;
  int32_t maximumSignificantDigits = -1;
  bool useGrouping = true;
  bool hasUseGrouping = false;
  std::u16string notation = u"standard";
  std::u16string signDisplay = u"auto";
};

// Field type names for number format parts
static const char* numFieldToTypeName(int32_t field) {
  switch (field) {
    case UNUM_INTEGER_FIELD: return "integer";
    case UNUM_FRACTION_FIELD: return "fraction";
    case UNUM_DECIMAL_SEPARATOR_FIELD: return "decimal";
    case UNUM_GROUPING_SEPARATOR_FIELD: return "group";
    case UNUM_CURRENCY_FIELD: return "currency";
    case UNUM_PERCENT_FIELD: return "percent";
    case UNUM_SIGN_FIELD: return "minusSign";
    default: return "unknown";
  }
}
} // namespace

NumberFormat::NumberFormat() = default;
NumberFormat::~NumberFormat() = default;

vm::CallResult<std::vector<std::u16string>> NumberFormat::supportedLocalesOf(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  const auto& available = getAvailableLocales();
  std::vector<std::u16string> supported;
  
  for (const auto& locale : *canonicalLocales) {
    if (std::find(available.begin(), available.end(), locale) != available.end()) {
      supported.push_back(locale);
    }
  }
  
  return supported;
}

vm::CallResult<std::unique_ptr<NumberFormat>> NumberFormat::create(
    vm::Runtime& runtime,
    const std::vector<std::u16string>& locales,
    const Options& options) noexcept {
  
  auto canonicalLocales = canonicalizeLocaleList(runtime, locales);
  if (canonicalLocales == vm::ExecutionStatus::EXCEPTION) {
    return vm::ExecutionStatus::EXCEPTION;
  }
  
  auto instance = std::make_unique<NumberFormatHarmony>();
  instance->locale = resolveLocale(*canonicalLocales);
  std::string icuLocale = bcp47ToICULocale(instance->locale);
  
  // Parse style option
  auto styleIt = options.find(u"style");
  if (styleIt != options.end() && styleIt->second.isString()) {
    instance->style = styleIt->second.getString();
  }

  // Parse currency
  auto currencyIt = options.find(u"currency");
  if (currencyIt != options.end() && currencyIt->second.isString()) {
    instance->currency = currencyIt->second.getString();
  }

  // Parse notation
  auto notationIt = options.find(u"notation");
  if (notationIt != options.end() && notationIt->second.isString()) {
    instance->notation = notationIt->second.getString();
  }

  // Parse signDisplay
  auto signDisplayIt = options.find(u"signDisplay");
  if (signDisplayIt != options.end() && signDisplayIt->second.isString()) {
    instance->signDisplay = signDisplayIt->second.getString();
  }

  // Parse minimumFractionDigits
  auto minFracIt = options.find(u"minimumFractionDigits");
  if (minFracIt != options.end() && minFracIt->second.isNumber()) {
    instance->minimumFractionDigits = static_cast<int32_t>(minFracIt->second.getNumber());
  }

  // Parse maximumFractionDigits
  auto maxFracIt = options.find(u"maximumFractionDigits");
  if (maxFracIt != options.end() && maxFracIt->second.isNumber()) {
    instance->maximumFractionDigits = static_cast<int32_t>(maxFracIt->second.getNumber());
  }

  // Parse minimumSignificantDigits
  auto minSigIt = options.find(u"minimumSignificantDigits");
  if (minSigIt != options.end() && minSigIt->second.isNumber()) {
    instance->minimumSignificantDigits = static_cast<int32_t>(minSigIt->second.getNumber());
  }

  // Parse maximumSignificantDigits
  auto maxSigIt = options.find(u"maximumSignificantDigits");
  if (maxSigIt != options.end() && maxSigIt->second.isNumber()) {
    instance->maximumSignificantDigits = static_cast<int32_t>(maxSigIt->second.getNumber());
  }

  // Parse useGrouping
  auto useGroupingIt = options.find(u"useGrouping");
  if (useGroupingIt != options.end() && useGroupingIt->second.isBool()) {
    instance->hasUseGrouping = true;
    instance->useGrouping = useGroupingIt->second.getBool();
  }

  // Determine ICU format style based on notation and style options.
  // Priority: notation overrides style when both are specified (ECMA-402
  // treats notation as a modifier on top of the base style).
  UNumberFormatStyle icuStyle = UNUM_DECIMAL;
  if (instance->notation == u"scientific") {
    icuStyle = UNUM_SCIENTIFIC;
  } else if (instance->notation == u"compact") {
    icuStyle = UNUM_DECIMAL_COMPACT_SHORT;
  } else if (instance->style == u"currency") {
    icuStyle = UNUM_CURRENCY;
  } else if (instance->style == u"percent") {
    icuStyle = UNUM_PERCENT;
  }

  UErrorCode status = U_ZERO_ERROR;
  instance->formatter = unum_open(icuStyle, nullptr, 0, icuLocale.c_str(), nullptr, &status);

  if (U_FAILURE(status)) {
    return runtime.raiseRangeError("Failed to create number formatter");
  }

  // Resolve numberingSystem from locale
  instance->numberingSystem = resolveNumberingSystem(icuLocale.c_str());

  // Apply options to formatter
  if (instance->minimumFractionDigits >= 0) {
    unum_setAttribute(instance->formatter, UNUM_MIN_FRACTION_DIGITS, instance->minimumFractionDigits);
  }
  if (instance->maximumFractionDigits >= 0) {
    unum_setAttribute(instance->formatter, UNUM_MAX_FRACTION_DIGITS, instance->maximumFractionDigits);
  }
  if (instance->minimumSignificantDigits >= 0) {
    unum_setAttribute(instance->formatter, UNUM_MIN_SIGNIFICANT_DIGITS, instance->minimumSignificantDigits);
  }
  if (instance->maximumSignificantDigits >= 0) {
    unum_setAttribute(instance->formatter, UNUM_MAX_SIGNIFICANT_DIGITS, instance->maximumSignificantDigits);
  }
  if (instance->hasUseGrouping) {
    unum_setAttribute(instance->formatter, UNUM_GROUPING_USED, instance->useGrouping ? 1 : 0);
  }

  // Apply sign display: "always" shows + on non-negative numbers
  if (instance->signDisplay == u"always") {
    unum_setAttribute(instance->formatter, UNUM_SIGN_ALWAYS_SHOWN, 1);
  }

  // Set currency if specified
  if (!instance->currency.empty() && instance->style == u"currency") {
    status = U_ZERO_ERROR;
    std::string currencyStr(instance->currency.begin(), instance->currency.end());
    UChar curUChar[8] = {0};
    for (size_t i = 0; i < currencyStr.size() && i < 7; ++i) {
      curUChar[i] = static_cast<UChar>(currencyStr[i]);
    }
    unum_setTextAttribute(instance->formatter, UNUM_CURRENCY_CODE, curUChar,
                         static_cast<int32_t>(instance->currency.size()), &status);
  }
  
  return instance;
}

Options NumberFormat::resolvedOptions() noexcept {
  auto* self = static_cast<NumberFormatHarmony*>(this);
  Options opts;
  opts.emplace(u"locale", Option(self->locale));
  opts.emplace(u"numberingSystem", Option(self->numberingSystem));
  opts.emplace(u"style", Option(self->style));
  if (!self->currency.empty()) opts.emplace(u"currency", Option(self->currency));
  if (self->minimumFractionDigits >= 0)
    opts.emplace(u"minimumFractionDigits", Option(static_cast<double>(self->minimumFractionDigits)));
  if (self->maximumFractionDigits >= 0)
    opts.emplace(u"maximumFractionDigits", Option(static_cast<double>(self->maximumFractionDigits)));
  if (self->minimumSignificantDigits >= 0)
    opts.emplace(u"minimumSignificantDigits", Option(static_cast<double>(self->minimumSignificantDigits)));
  if (self->maximumSignificantDigits >= 0)
    opts.emplace(u"maximumSignificantDigits", Option(static_cast<double>(self->maximumSignificantDigits)));
  if (self->hasUseGrouping)
    opts.emplace(u"useGrouping", Option(self->useGrouping));
  opts.emplace(u"notation", Option(self->notation));
  opts.emplace(u"signDisplay", Option(self->signDisplay));
  return opts;
}

std::u16string NumberFormat::format(double number) noexcept {
  auto* self = static_cast<NumberFormatHarmony*>(this);
  if (!self->formatter) {
    return u"";
  }
  
  UErrorCode status = U_ZERO_ERROR;
  int32_t resultLen = 64;
  std::vector<UChar> result(resultLen);
  
  int32_t len = unum_formatDouble(self->formatter, number, result.data(), resultLen, nullptr, &status);
  
  if (status == U_BUFFER_OVERFLOW_ERROR) {
    result.resize(len);
    status = U_ZERO_ERROR;
    len = unum_formatDouble(self->formatter, number, result.data(), len, nullptr, &status);
  }
  
  if (U_FAILURE(status)) {
    return u"";
  }
  
  return fromUChar(result.data(), len);
}

std::vector<Part> NumberFormat::formatToParts(double number) noexcept {
  auto* self = static_cast<NumberFormatHarmony*>(this);
  std::vector<Part> parts;
  if (!self->formatter) {
    Part part;
    part[u"type"] = u"integer";
    part[u"value"] = u"";
    parts.push_back(std::move(part));
    return parts;
  }

  UErrorCode status = U_ZERO_ERROR;
  UFieldPositionIterator* fpositer = ufieldpositer_open(&status);
  if (U_FAILURE(status) || !fpositer) {
    // Fallback: return single part
    Part part;
    part[u"type"] = u"integer";
    part[u"value"] = format(number);
    parts.push_back(std::move(part));
    return parts;
  }

  int32_t resultLen = 64;
  std::vector<UChar> result(resultLen);

  status = U_ZERO_ERROR;
  int32_t len = unum_formatDoubleForFields(self->formatter, number, result.data(), resultLen, fpositer, &status);

  if (status == U_BUFFER_OVERFLOW_ERROR) {
    result.resize(len);
    status = U_ZERO_ERROR;
    len = unum_formatDoubleForFields(self->formatter, number, result.data(), len, fpositer, &status);
  }

  if (U_FAILURE(status)) {
    ufieldpositer_close(fpositer);
    Part part;
    part[u"type"] = u"integer";
    part[u"value"] = u"";
    parts.push_back(std::move(part));
    return parts;
  }

  // Iterate over field positions
  int32_t field = 0;
  int32_t begin = 0;
  int32_t end = 0;
  int32_t prevEnd = 0;
  std::u16string formattedStr = fromUChar(result.data(), len);

  while (1) {
    field = ufieldpositer_next(fpositer, &begin, &end);
    if (field < 0) break;

    // Add literal part between previous field and this field
    if (begin > prevEnd) {
      Part literalPart;
      literalPart[u"type"] = u"literal";
      literalPart[u"value"] = formattedStr.substr(prevEnd, begin - prevEnd);
      parts.push_back(std::move(literalPart));
    }

    // Add field part
    Part fieldPart;
    const char* typeName = numFieldToTypeName(field);
    for (const char* p = typeName; *p; ++p) {
      fieldPart[u"type"].push_back(static_cast<char16_t>(*p));
    }
    // Map sign field to plusSign or minusSign
    if (field == UNUM_SIGN_FIELD) {
      fieldPart[u"type"] = (number >= 0 && self->signDisplay == u"always") ? u"plusSign" : u"minusSign";
    }
    fieldPart[u"value"] = formattedStr.substr(begin, end - begin);
    parts.push_back(std::move(fieldPart));

    prevEnd = end;
  }

  // Add trailing literal
  if (prevEnd < len) {
    Part literalPart;
    literalPart[u"type"] = u"literal";
    literalPart[u"value"] = formattedStr.substr(prevEnd, len - prevEnd);
    parts.push_back(std::move(literalPart));
  }

  // Post-process: split integer parts that contain group separators.
  // ICU may return the entire integer (e.g. "1,234") as a single
  // UNUM_INTEGER_FIELD, but ECMA-402 expects separate integer and group parts.
  {
    std::vector<Part> processed;
    processed.reserve(parts.size() + 8);
    for (const auto& part : parts) {
      if (part.count(u"type") && part.at(u"type") == u"integer") {
        const std::u16string& val = part.at(u"value");
        size_t lastPos = 0;
        bool hasGroup = false;
        for (size_t i = 0; i < val.size(); ++i) {
          if (val[i] < u'0' || val[i] > u'9') {
            hasGroup = true;
            if (i > lastPos) {
              Part intPart;
              intPart[u"type"] = u"integer";
              intPart[u"value"] = val.substr(lastPos, i - lastPos);
              processed.push_back(std::move(intPart));
            }
            Part groupPart;
            groupPart[u"type"] = u"group";
            groupPart[u"value"] = std::u16string(1, val[i]);
            processed.push_back(std::move(groupPart));
            lastPos = i + 1;
          }
        }
        if (hasGroup) {
          if (lastPos < val.size()) {
            Part intPart;
            intPart[u"type"] = u"integer";
            intPart[u"value"] = val.substr(lastPos);
            processed.push_back(std::move(intPart));
          }
        } else {
          processed.push_back(part);
        }
      } else {
        processed.push_back(part);
      }
    }
    parts = std::move(processed);
  }

  // If no parts were added, return the whole string as integer
  if (parts.empty()) {
    Part part;
    part[u"type"] = u"integer";
    part[u"value"] = formattedStr;
    parts.push_back(std::move(part));
  }

  ufieldpositer_close(fpositer);
  return parts;
}

} // namespace platform_intl
} // namespace hermes
