/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/BCGen/Interval.h"

namespace hermes {

/// \return the first segment in the sorted \p segments that ends at \p loc or
/// later.
static const Segment *firstEndingAt(
    llvh::ArrayRef<Segment> segments,
    size_t loc) {
  return std::lower_bound(
      segments.begin(), segments.end(), loc, [](Segment s, size_t loc) {
        return s.end_ < loc;
      });
}

bool Interval::intersects(const Interval &other) const {
  if (segments_.empty() || other.segments_.empty())
    return false;
  // Skip the segments that end before the other interval starts.
  const Segment *a = firstEndingAt(segments_, other.start());
  const Segment *b = firstEndingAt(other.segments_, start());
  // Two segments that do not intersect are ordered: one ends no later than
  // the other starts. The earlier one cannot intersect any later segment of
  // the other list either, since those start no earlier.
  while (a != segments_.end() && b != other.segments_.end()) {
    if (a->intersects(*b))
      return true;
    if (a->end_ <= b->start_)
      ++a;
    else
      ++b;
  }
  return false;
}

void Interval::add(Segment other) {
  // The segments usually arrive in increasing order. Then it is enough to look
  // at the last one, and a search in a long list is slow.
  if (segments_.empty() || segments_.back().end_ < other.start_) {
    segments_.push_back(other);
    return;
  }
  if (segments_.back().start_ <= other.start_) {
    segments_.back().merge(other);
    return;
  }
  // Find the segments that intersect or touch `other`: [first, last).
  Segment *first =
      const_cast<Segment *>(firstEndingAt(segments_, other.start_));
  Segment *last = first;
  while (last != segments_.end() && last->start_ <= other.end_)
    ++last;
  if (first == last) {
    segments_.insert(first, other);
    return;
  }
  // Replace them with one segment.
  first->merge(other);
  first->end_ = std::max(first->end_, last[-1].end_);
  if (first + 1 != last)
    segments_.erase(first + 1, last);
}

void Interval::add(const Interval &other) {
  if (other.segments_.size() <= 1) {
    for (Segment s : other.segments_)
      add(s);
    return;
  }
  llvh::SmallVector<Segment, 2> merged;
  merged.reserve(segments_.size() + other.segments_.size());
  const Segment *a = segments_.begin();
  const Segment *b = other.segments_.begin();
  while (a != segments_.end() || b != other.segments_.end()) {
    bool takeA = b == other.segments_.end() ||
        (a != segments_.end() && a->start_ <= b->start_);
    Segment next = takeA ? *a++ : *b++;
    // The segments arrive in the order of their starts.
    if (!merged.empty() && next.start_ <= merged.back().end_)
      merged.back().merge(next);
    else
      merged.push_back(next);
  }
  segments_ = std::move(merged);
}

llvh::raw_ostream &operator<<(llvh::raw_ostream &OS, const Segment &segment) {
  if (segment.empty()) {
    OS << "[empty]";
    return OS;
  }

  OS << "[" << segment.start_ << "..." << segment.end_ << ") ";
  return OS;
}

llvh::raw_ostream &operator<<(llvh::raw_ostream &OS, const Interval &interval) {
  for (const Segment &s : interval.segments()) {
    OS << s;
  }
  return OS;
}

} // namespace hermes
