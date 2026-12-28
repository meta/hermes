/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/SparseArrayStorage.h"

#include "hermes/Support/ErrorHandling.h"
#include "hermes/VM/JSArray.h"
#include "hermes/VM/Metadata.h"
#include "hermes/VM/Runtime.h"
#include "hermes/VM/TwineChar16.h"

#include "llvh/ADT/SmallVector.h"

#include <algorithm>
#include <limits>

namespace hermes {
namespace vm {

const VTable SparseArrayStorage::vt(
    SparseArrayStorage::getCellKind(),
    0,
    /* allowLargeAlloc */ true,
    nullptr,
    nullptr,
    nullptr
#ifdef HERMES_MEMORY_INSTRUMENTATION
    ,
    VTable::HeapSnapshotMetadata{
        HeapSnapshot::NodeType::Array,
        nullptr,
        nullptr,
        nullptr,
        nullptr}
#endif
);

void SparseArrayStorageBuildMeta(const GCCell *cell, Metadata::Builder &mb) {
  const auto *self = static_cast<const SparseArrayStorage *>(cell);
  mb.setVTable(&SparseArrayStorage::vt);
  // The GC does not read the keys, the hash table and the flags.
  mb.addArray(
      "values",
      self->values(),
      &self->size_,
      sizeof(GCSmallHermesValueInLargeObj));
}

void SparseArrayStorage::staticAsserts() {
  // maxCapacity() relies on this.
  static_assert(
      allocationSize(1) ==
              sizeof(SparseArrayStorage) + kEntrySize +
                  tableSize(1) * sizeof(uint32_t) &&
          allocationSize(1000) ==
              sizeof(SparseArrayStorage) + 1000 * kEntrySize +
                  tableSize(1000) * sizeof(uint32_t),
      "There must be no padding between the trailing arrays");
  constexpr auto cellSize = [](uint64_t capacity) {
    return llvh::alignTo<HeapAlign>(
        sizeof(SparseArrayStorage) + capacity * kEntrySize +
        uint64_t{tableSize(capacity)} * sizeof(uint32_t));
  };
  static_assert(
      cellSize(maxCapacity()) <= std::numeric_limits<uint32_t>::max() &&
          cellSize(uint64_t{maxCapacity()} + 1) >
              std::numeric_limits<uint32_t>::max(),
      "maxCapacity() must be the largest capacity whose size fits");
  static_assert(
      tableSize(0) == 1 && tableSize(1) == 2 && tableSize(2) == 4 &&
          tableSize(5) == 8 && tableSize(6) == 16,
      "The hash table must be at most two thirds full, with a free slot");
  llvm_unreachable("staticAsserts must never be called.");
}

SparseArrayStorage *SparseArrayStorage::tryCreate(
    Runtime &runtime,
    size_type capacity) {
  assert(capacity <= maxCapacity() && "the capacity is too large");
  return runtime.makeAVariable<
      SparseArrayStorage,
      HasFinalizer::No,
      LongLived::No,
      CanBeLarge::Yes,
      MayFail::Yes>(allocationSize(capacity), capacity);
}

CallResult<PseudoHandle<SparseArrayStorage>> SparseArrayStorage::create(
    Runtime &runtime,
    size_type capacity) {
  if (LLVM_UNLIKELY(capacity > maxCapacity()))
    return throwAllocationFailure(runtime, capacity);
  auto *cell = tryCreate(runtime, capacity);
  if (LLVM_UNLIKELY(!cell))
    return throwAllocationFailure(runtime, capacity);
  return createPseudoHandle(cell);
}

ExecutionStatus SparseArrayStorage::throwAllocationFailure(
    Runtime &runtime,
    size_type capacity) {
  // Record the fact that this error occurred.
  HERMES_EXTRA_DEBUG(runtime.getCrashManager().setCustomData(
      "Hermes_SparseArrayStorage_overflow", "1"));
  return runtime.raiseRangeError(
      TwineChar16(
          "Requested an array size that fails to allocate: "
          "Requested elements = ") +
      capacity);
}

ExecutionStatus SparseArrayStorage::grow(
    MutableHandle<SparseArrayStorage> &self,
    Runtime &runtime,
    Handle<ArrayImpl> owner) {
  assert(self->size() == self->capacity() && "only a full storage grows");
  assert(
      *self == owner->getSparseStorageUnsafe(runtime) &&
      "the storage must belong to the array");
  // Doubling must not overflow. With maxCapacity() elements, this asks for one
  // entry more, which create() rejects.
  const size_type num = self->numElements();
  auto newRes = create(
      runtime,
      std::max(
          {std::min(num, maxCapacity() / 2) * 2, num + 1, kMinGrownCapacity}));
  if (LLVM_UNLIKELY(newRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  replace(self, runtime, owner, newRes->get());
  return ExecutionStatus::RETURNED;
}

void SparseArrayStorage::replace(
    MutableHandle<SparseArrayStorage> &self,
    Runtime &runtime,
    Handle<ArrayImpl> owner,
    SparseArrayStorage *newStorage) {
  NoAllocScope noAlloc{runtime};
  newStorage->initCopyOf(*self, runtime.getHeap());
  self.set(newStorage);
  owner->setIndexedStorage(runtime, newStorage, runtime.getHeap());
}

uint32_t SparseArrayStorage::truncate(
    MutableHandle<SparseArrayStorage> &self,
    Runtime &runtime,
    Handle<ArrayImpl> owner,
    uint32_t newLength,
    uint32_t currentLength,
    bool sealed) {
  assert(
      *self == owner->getSparseStorageUnsafe(runtime) &&
      "the storage must belong to the array");
  GC &gc = runtime.getHeap();
  // Either go over the entries that are in no order, or, if that is less work,
  // look up every index that goes away. A lookup takes about four times as long
  // as going over an entry.
  const size_type numUnordered = self->size() - self->numAscending_;
  const uint32_t numIndices = currentLength - newLength;
  const bool byIndex = numUnordered != 0 && numIndices - 1 <= numUnordered / 4;
  const uint32_t res = byIndex
      ? self->markDeletedByIndex(newLength, currentLength, sealed, gc)
      : self->markDeletedByEntry(newLength, sealed, gc);
  // By index, one more lookup finds an element that has to stay.
  self->truncateWork_ +=
      byIndex ? currentLength - res + (res != newLength) : numUnordered;

  // At least half of the capacity was used before, so the time to copy the
  // storage is part of the time for adding those entries.
  const size_type num = self->numElements();
  if (self->capacity() > kMaxUnshrunkCapacity && num <= self->capacity() / 8) {
    if (auto *smaller =
            tryCreate(runtime, std::max(num * 2, kMinGrownCapacity))) {
      replace(self, runtime, owner, smaller);
      return res;
    }
  }

  if (self->numAscending_ != self->size() &&
      self->truncateWork_ / kSortWork > self->size()) {
    // Going over the entries that are in no order has taken about as long as it
    // takes to sort all entries. So sort them, or cutting off an element again
    // and again would take quadratic time.
    self->sortFrom(0, gc);
    self->truncateWork_ = 0;
  } else if (!byIndex && self->canDropAscending(numUnordered)) {
    // The entries after them keep the deleted ascending ones from being
    // dropped. The latter pay for moving the former.
    self->sortFrom(self->numAscending_, gc);
  } else {
    self->dropDeletedAtEnd();
  }
  return res;
}

bool SparseArrayStorage::canDropAscending(size_type num) const {
  if (num == 0 || num > numAscending_)
    return false;
  for (size_type pos = numAscending_ - num; pos != numAscending_; ++pos) {
    if (!isDeleted(pos))
      return false;
  }
  return true;
}

uint32_t SparseArrayStorage::markDeletedByIndex(
    uint32_t newLength,
    uint32_t currentLength,
    bool sealed,
    GC &gc) {
  for (uint32_t length = currentLength; length != newLength; --length) {
    const auto pos = find(length - 1);
    if (!pos)
      continue;
    if (sealed || !flags(*pos).configurable)
      return length;
    markDeleted(*pos, gc);
  }
  return newLength;
}

uint32_t SparseArrayStorage::markDeletedByEntry(
    uint32_t newLength,
    bool sealed,
    GC &gc) {
  const auto isConfigurable = [this, sealed](size_type pos) {
    return !sealed && flags(pos).configurable;
  };
  const uint32_t *const entryKeys = keys();
  const size_type sz = size();

  // Find the last element that has to stay among the entries that are in no
  // order. Then delete the ascending ones, from the last one down, until one
  // that has to stay, and then those in no order that come after it. Most keys
  // are too small, so test them first.
  uint32_t res = newLength;
  for (size_type pos = numAscending_; pos != sz; ++pos) {
    if (LLVM_UNLIKELY(entryKeys[pos] >= res) && !isDeleted(pos) &&
        !isConfigurable(pos))
      res = entryKeys[pos] + 1;
  }
  for (size_type pos = numAscending_; pos != 0 && entryKeys[pos - 1] >= res;
       --pos) {
    if (isDeleted(pos - 1))
      continue;
    if (!isConfigurable(pos - 1)) {
      res = entryKeys[pos - 1] + 1;
      break;
    }
    markDeleted(pos - 1, gc);
  }
  for (size_type pos = numAscending_; pos != sz; ++pos) {
    if (LLVM_UNLIKELY(entryKeys[pos] >= res) && !isDeleted(pos))
      markDeleted(pos, gc);
  }
  return res;
}

void SparseArrayStorage::sortFrom(size_type from, GC &gc) {
  struct Element {
    uint32_t key;
    SparseEntryFlags flags;
    SmallHermesValue value;
  };
  // Deleting the value marks it for the GC, if that is marking, so it does no
  // harm that the GC does not see it here. Nothing allocates in the GC heap.
  llvh::SmallVector<Element, 8> elements;
  size_t numSorted = 0;
  for (size_type pos = from, sz = size(); pos != sz; ++pos) {
    if (isDeleted(pos))
      continue;
    elements.push_back({key(pos), flags(pos), value(pos)});
    if (pos < numAscending_)
      ++numSorted;
    markDeleted(pos, gc);
  }
  dropDeletedAtEnd();

  // Sort pointers, because a SmallHermesValue cannot be assigned.
  llvh::SmallVector<const Element *, 8> sorted;
  sorted.reserve(elements.size());
  for (const Element &elem : elements)
    sorted.push_back(&elem);
  const auto isLess = [](const Element *a, const Element *b) {
    return a->key < b->key;
  };
  const auto unordered = sorted.begin() + numSorted;
  std::sort(unordered, sorted.end(), isLess);
  std::inplace_merge(sorted.begin(), unordered, sorted.end(), isLess);
  for (const Element *elem : sorted)
    insertWithinCapacity(elem->key, elem->flags, elem->value, gc);
}

std::vector<uint32_t> SparseArrayStorage::sortedKeys(
    bool onlyEnumerable) const {
  std::vector<uint32_t> res;
  res.reserve(numElements_);
  const auto addKeys = [&](size_type from, size_type to) {
    for (size_type pos = from; pos != to; ++pos) {
      const SparseEntryFlags f = flags(pos);
      if (!f.deleted && (f.enumerable || !onlyEnumerable))
        res.push_back(key(pos));
    }
  };
  addKeys(0, numAscending_);
  const size_t numSorted = res.size();
  addKeys(numAscending_, size());
  if (res.size() != numSorted) {
    const auto rest = res.begin() + numSorted;
    if (!std::is_sorted(rest, res.end()))
      std::sort(rest, res.end());
    std::inplace_merge(res.begin(), rest, res.end());
  }
  return res;
}

void SparseArrayStorage::append(
    uint32_t key,
    SparseEntryFlags f,
    SmallHermesValue v,
    GC &gc) {
  const size_type sz = size();
  assert(sz < capacity_ && "the storage is full");

  // The slot after the last value is uninitialized memory for the GC, so it
  // needs the constructor's write barrier.
  new (&values()[sz]) GCSmallHermesValueInLargeObj(v, this, gc);
  keys()[sz] = key;
  entryFlags()[sz] = f;
  if (numAscending_ == sz && (sz == 0 || key > keys()[sz - 1]))
    ++numAscending_;
  ++numElements_;
  size_.store(sz + 1, std::memory_order_release);
}

void SparseArrayStorage::insertWithinCapacity(
    uint32_t key,
    SparseEntryFlags f,
    SmallHermesValue v,
    GC &gc) {
  assert(
      key != std::numeric_limits<uint32_t>::max() &&
      "the key must be an index");
  assert(!f.deleted && "only erase() deletes an element");

  size_type pos = key - firstKey_;
  if (pos >= numConsecutive_) {
    const size_type sz = size();
    if (sz == numConsecutive_ && (sz == 0 || pos == sz)) {
      if (sz == 0)
        firstKey_ = key;
      ++numConsecutive_;
      pos = sz;
    } else {
      uint32_t &slot = findSlot(key);
      if (slot == kNoEntry)
        slot = sz;
      pos = slot;
    }
    if (pos == sz) {
      append(key, f, v, gc);
      return;
    }
  }
  assert(isDeleted(pos) && "there is an element with this key");
  values()[pos].set(v, this, gc);
  entryFlags()[pos] = f;
  ++numElements_;
}

void SparseArrayStorage::markDeleted(size_type pos, GC &gc) {
  assert(!isDeleted(pos) && "the entry must be an element");
  values()[pos].setNonPtr(SmallHermesValue::encodeEmptyValue(), gc);
  SparseEntryFlags deletedFlags{};
  deletedFlags.deleted = 1;
  entryFlags()[pos] = deletedFlags;
  --numElements_;
}

void SparseArrayStorage::dropDeletedAtEnd() {
  size_type sz = size();
  if (numElements_ == 0 && sz > tableMask_ / 16) {
    // Clearing the hash table takes less time than freeing each slot.
    std::fill_n(table(), tableMask_ + 1, kNoEntry);
    sz = 0;
  }
  // The slots were taken in the order of the positions. So when that of the
  // last entry is freed, no other entry is behind it in a search.
  for (; sz != 0 && isDeleted(sz - 1); --sz) {
    if (sz > numConsecutive_)
      findSlot(key(sz - 1)) = kNoEntry;
  }
  numConsecutive_ = std::min(numConsecutive_, sz);
  numAscending_ = std::min(numAscending_, sz);
  // The write barriers have run for the values of the deleted entries.
  size_.store(sz, std::memory_order_release);
}

void SparseArrayStorage::initCopyOf(const SparseArrayStorage *src, GC &gc) {
  assert(size() == 0 && "the storage must be empty");
  assert(src->numElements() <= capacity_ && "no room for the elements");
  for (size_type pos = 0, sz = src->size(); pos != sz; ++pos) {
    if (!src->isDeleted(pos)) {
      insertWithinCapacity(src->key(pos), src->flags(pos), src->value(pos), gc);
    }
  }
}

} // namespace vm
} // namespace hermes
