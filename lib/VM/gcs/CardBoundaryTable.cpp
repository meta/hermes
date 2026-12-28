/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define DEBUG_TYPE "gc"

#include "hermes/VM/CardBoundaryTable.h"
#include "hermes/VM/AlignedHeapSegment.h"
#include "hermes/VM/GCCell.h"

#include "hermes/Support/OSCompat.h"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <functional>

namespace hermes {
namespace vm {

void CardBoundaryTable::updateBoundaries(
    CardBoundaryTable::Boundary *boundary,
    const char *start,
    const char *end) {
  assert(boundary != nullptr && "Need a boundary cursor");
  assert(
      FixedSizeHeapSegment::containedInSame(start, end - 1) &&
      "The boundary range must be covered by the same segment");
  assert(
      storageStart(start) <= start && end <= storageEnd(start) &&
      "Precondition: [start, end) must be covered by this table.");
  assert(
      boundary->index() == addressToIndex(boundary->address()) &&
      "Precondition: boundary's index must correspond to its address in this table.");
  // We must always have just crossed the boundary of the next card:
  assert(
      start <= boundary->address() && boundary->address() < end &&
      "Precondition: must have crossed boundary.");
  // The object may be large, and may cross multiple cards, but first
  // handle the first card.
  boundaries_[boundary->index()] =
      (boundary->address() - start) >> LogHeapAlign;
  boundary->bump();

  // The cards after the first use a logarithmic scheme: one card gets
  // -1, two get -2, four get -3, etc., where each negative value k
  // indicates that we should go backwards by 2^(-k - 1) cards, and
  // consult the table there. Most cells are smaller than a card and end
  // here.
  if (boundary->address() >= end)
    return;
  // The number of cards that start in [boundary->address(), end).
  size_t remaining =
      (end - boundary->address() + kCardSize - 1) >> kLogCardSize;
  size_t index = boundary->index();
  *boundary =
      Boundary(index + remaining, boundary->address() + remaining * kCardSize);
  // Fill run by run: a free cell that covers most of a segment has
  // thousands of entries in about a dozen runs. 7 bits of exponent
  // handle any object size, so the int8_t cannot overflow.
  int8_t currentExp = 0;
  size_t runLength = 1;
  do {
    size_t n = std::min(runLength, remaining);
    std::memset(boundaries_ + index, encodeExp(currentExp), n);
    index += n;
    remaining -= n;
    ++currentExp;
    runLength *= 2;
  } while (remaining != 0);
}

GCCell *CardBoundaryTable::firstObjForCard(
    const char *lowLim,
    const char *hiLim,
    unsigned index) const {
  int8_t val = boundaries_[index];

  // If val is negative, it means skip backwards some number of cards.
  // In general, for an object crossing 2^N cards, a query for one of
  // those cards will examine at most N entries in the table.
  while (val < 0) {
    index -= 1 << decodeExp(val);
    val = boundaries_[index];
  }

  char *boundary = const_cast<char *>(indexToAddress(lowLim, index));
  char *resPtr = boundary - (val << LogHeapAlign);
  return reinterpret_cast<GCCell *>(resPtr);
}

#ifdef HERMES_SLOW_DEBUG
void CardBoundaryTable::verifyBoundaries(char *start, char *level) const {
  // Start should be card-aligned.
  assert(isCardAligned(start));
  auto *lowLim = storageStart(start);
  auto *hiLim = storageEnd(start);
  size_t endIndex = (hiLim - lowLim) >> kLogCardSize;
  for (unsigned index = addressToIndex(start); index < endIndex; index++) {
    const char *boundary = indexToAddress(lowLim, index);
    if (level <= boundary) {
      break;
    }
    GCCell *cell = firstObjForCard(lowLim, hiLim, index);
    // Should be a valid cell.
    assert(
        cell->isValid() &&
        "Card object boundary is broken: firstObjForCard yields invalid cell.");
    char *cellPtr = reinterpret_cast<char *>(cell);
    // And it should extend across the card boundary.
    assert(
        cellPtr <= boundary &&
        boundary < (cellPtr + cell->getAllocatedSize()) &&
        "Card object boundary is broken: first obj doesn't extend into card");
  }
}

GCCell *CardBoundaryTable::findObjectContaining(
    const char *lowLim,
    const char *hiLim,
    const void *loc) const {
  GCCell *obj = firstObjForCard(lowLim, hiLim, addressToIndex(loc));
  while (obj->nextCell() < loc)
    obj = obj->nextCell();
  return obj;
}
#endif // HERMES_SLOW_DEBUG

} // namespace vm
} // namespace hermes
#undef DEBUG_TYPE
