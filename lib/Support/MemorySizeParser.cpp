/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/Support/MemorySizeParser.h"

#include <cerrno>
#include <cstdint>

namespace hermes::cli {

/// Validate that \p size is always within the range of gcheapsize_t. And when
/// compressed pointers are enabled, it must be less than 2^32.
static bool validateSize([[maybe_unused]] uint64_t size) {
#ifdef HERMESVM_COMPRESSED_POINTERS
  if (size >= (1ULL << 32))
    return false;
#endif
#if SIZE_MAX < UINT64_MAX
  // Memory size can't go beyond the maximum of gcheapsize_t. Only meaningful
  // where size_t is narrower than uint64_t (e.g. 32-bit); on platforms where
  // they're the same width (e.g. 64-bit Windows) this comparison is always
  // true, so it's compiled out to avoid -Wtautological-type-limit-compare.
  if (size > std::numeric_limits<size_t>::max())
    return false;
#endif
  return true;
}

bool MemorySizeParser::parse(
    llvh::cl::Option &O,
    llvh::StringRef ArgName,
    const std::string &Arg,
    MemorySize &Val) {
  const char *ArgStart = Arg.c_str();
  char *End;

  // strtoull skips leading whitespace and accepts a sign, negating the value
  // for '-' instead of rejecting it. Require the number to start the argument.
  if (Arg[0] < '0' || Arg[0] > '9') {
    return O.error("'" + Arg + "' value invalid for file size argument!");
  }

  // Parse integer part, leaving 'End' pointing to the first non-integer char
  errno = 0;
  Val.bytes = strtoull(ArgStart, &End, 0);
  if (errno == ERANGE)
    return O.error("Memory size is too large: " + Arg);

  if (!validateSize(Val.bytes))
    return O.error("Memory size is too large: " + std::to_string(Val.bytes));

  enum ParserState {
    SawNum,
    SawPrefix,
    SawPrefixPlusI,
    SawWholeSpec,
    Error,
  };

  ParserState state = SawNum;

  while (1) {
    if (state == Error) {
      return O.error("'" + Arg + "' value invalid for file size argument!");
    }
    char c = *End++;
    switch (c) {
      case 0:
        if (state == SawPrefixPlusI) {
          state = Error;
        } else {
          if (!validateSize(Val.bytes))
            return O.error(
                "Memory size is too large: " + std::to_string(Val.bytes));
          return false; // No error
        }
        break;
      case 'i': // Ignore the 'i' in KiB if people use that
        if (state == SawPrefix) {
          state = SawPrefixPlusI;
        } else {
          state = Error;
        }
        break;
      case 'b':
      case 'B': // Ignore B suffix
        if (state == SawWholeSpec) {
          state = Error;
        } else {
          state = SawWholeSpec;
        }
        break;

      case 'g':
      case 'G':
      case 'm':
      case 'M':
      case 'k':
      case 'K':
        if (state != SawNum) {
          state = Error;
        } else {
          uint64_t factor = 1;
          switch (c) {
            case 'g':
            case 'G':
              factor = 1024 * 1024 * 1024;
              break;
            case 'm':
            case 'M':
              factor = 1024 * 1024;
              break;
            case 'k':
            case 'K':
              factor = 1024;
              break;
          }
          if (Val.bytes > UINT64_MAX / factor)
            return O.error("Memory size is too large: " + Arg);
          Val.bytes *= factor;
          state = SawPrefix;
        }
        break;

      default:
        // Print an error message if unrecognized character!
        return O.error("'" + Arg + "' value invalid for file size argument!");
    }
  }
}

} // namespace hermes::cli
