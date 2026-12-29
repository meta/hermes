/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_IR_INTEGERBOUND_H
#define HERMES_IR_INTEGERBOUND_H

#include "hermes/Support/OptValue.h"

#include <cmath>
#include <cstdint>

namespace hermes {

/// A bound for the magnitude of an integer that a program computes on doubles.
/// If there is one, the double is the exact integer. So its low 32 bits, which
/// is all that a bit operation needs, are those of the same computation modulo
/// 2^32.
/// There is no bound for a value that need not be an integer, or that can be
/// larger than 2^53, where doubles are rounded. It counts as unknown, so there
/// is none for the result of an operation on it either, not even for the
/// product with 0.
class IntegerBound {
  /// Every integer with a magnitude up to this is a double.
  static constexpr uint64_t kMaxExact = uint64_t{1} << 53;

  /// The bound, at most kMaxExact.
  OptValue<uint64_t> bound_{};

 public:
  /// Create no bound.
  IntegerBound() = default;

  /// Create the bound \p magnitude, or none if it is larger than 2^53.
  explicit IntegerBound(uint64_t magnitude) {
    if (magnitude <= kMaxExact)
      bound_ = magnitude;
  }

  /// \return the magnitude of \p number as a bound, or none if it is not an
  ///   integer.
  static IntegerBound of(double number) {
    double magnitude = std::fabs(number);
    // This is false for NaN.
    if (magnitude <= kMaxExact && std::trunc(magnitude) == magnitude)
      return IntegerBound{static_cast<uint64_t>(magnitude)};
    return {};
  }

  /// \return whether there is a bound.
  explicit operator bool() const {
    return bound_.hasValue();
  }

  /// \return the bound.
  /// \pre there is one.
  uint64_t getMagnitude() const {
    return *bound_;
  }

  /// \return the bound for the sum, and for the difference, of a value with
  ///   the bound \p a and one with the bound \p b.
  static IntegerBound sum(IntegerBound a, IntegerBound b) {
    if (!a || !b)
      return {};
    return IntegerBound{*a.bound_ + *b.bound_};
  }

  /// \return the bound for the product of a value with the bound \p a and one
  ///   with the bound \p b.
  static IntegerBound product(IntegerBound a, IntegerBound b) {
    if (!a || !b)
      return {};
    // The product can need more than 64 bits.
    if (*b.bound_ != 0 && *a.bound_ > kMaxExact / *b.bound_)
      return {};
    return IntegerBound{*a.bound_ * *b.bound_};
  }
};

} // namespace hermes

#endif // HERMES_IR_INTEGERBOUND_H
