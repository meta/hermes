/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_BCGEN_INTERVAL_H
#define HERMES_BCGEN_INTERVAL_H

#include "llvh/ADT/ArrayRef.h"
#include "llvh/ADT/SmallVector.h"
#include "llvh/Support/raw_ostream.h"

#include <algorithm>
#include <cassert>
#include <cstddef>

namespace hermes {

/// Segment is a value type that represents a consecutive half-open interval in
/// the range of [start, end).
struct Segment {
  size_t start_;
  size_t end_;

  explicit Segment(size_t start, size_t end) : start_(start), end_(end) {
    assert(end_ >= start_ && "invalid segment range");
  }

  /// \returns the size represented by the segment.
  size_t size() const {
    return end_ - start_;
  }

  /// \returns true if the segment is unused.
  bool empty() const {
    return size() == 0;
  }

  /// \returns true if the location \p loc falls inside the current range.
  bool contains(size_t loc) const {
    return loc < end_ && loc >= start_;
  }

  /// \return true if the segment \p other intersects with this segment.
  bool intersects(Segment other) const {
    return !(other.start_ >= end_ || start_ >= other.end_);
  }

  /// \return true if the segment \p other touches this segment.
  bool touches(Segment other) const {
    return other.start_ == end_ || start_ == other.end_;
  }

  /// Join the range of the other interval into the current interval.
  void merge(Segment other) {
    assert(
        (intersects(other) || touches(other)) &&
        "merging non overlapping segment");
    start_ = std::min(start_, other.start_);
    end_ = std::max(end_, other.end_);
  }
};

/// Interval is a collection of segments that represents a non-consecutive
/// half-open range.
class Interval {
  /// The segments in increasing order. No two of them intersect or touch.
  llvh::SmallVector<Segment, 2> segments_;

 public:
  explicit Interval() = default;

  explicit Interval(size_t start, size_t end) {
    add(Segment(start, end));
  }

  /// \return the segments in increasing order. No two of them intersect or
  /// touch.
  llvh::ArrayRef<Segment> segments() const {
    return segments_;
  }

  /// \return true if a segment of this interval intersects a segment of
  /// \p other. Intervals that only overlap within each other's holes do not
  /// intersect. Takes O(n + m) time for n and m segments.
  bool intersects(const Interval &other) const;

  /// Join the range of the other interval into the current interval. Takes
  /// O(n + m) time for n and m segments.
  void add(const Interval &other);

  /// Join the range of the other segment into the current interval. Takes
  /// O(n) time for n segments, or O(1) if \p other does not start before the
  /// last one.
  void add(Segment other);

  /// \returns the size represented by the interval.
  size_t size() const {
    return segments_.empty() ? 0 : end() - start();
  }

  /// \return the start of the first segment. The interval must not be empty.
  size_t start() const {
    assert(!segments_.empty() && "No segments in interval!");
    return segments_.front().start_;
  }

  /// \return the end of the last segment. The interval must not be empty.
  size_t end() const {
    assert(!segments_.empty() && "No segments in interval!");
    return segments_.back().end_;
  }
};

/// Print \p segment as `[start...end) `, or `[empty]`.
llvh::raw_ostream &operator<<(llvh::raw_ostream &OS, const Segment &segment);
/// Print all segments of \p interval in order.
llvh::raw_ostream &operator<<(llvh::raw_ostream &OS, const Interval &interval);

} // namespace hermes

#endif
