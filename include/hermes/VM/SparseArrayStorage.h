/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_SPARSEARRAYSTORAGE_H
#define HERMES_VM_SPARSEARRAYSTORAGE_H

#include "hermes/Support/OptValue.h"
#include "hermes/VM/GCCell.h"
#include "hermes/VM/Handle.h"
#include "hermes/VM/HeapAlign.h"
#include "hermes/VM/HermesValue-inline.h"
#include "hermes/VM/Metadata.h"
#include "hermes/VM/PropertyDescriptor.h"
#include "hermes/VM/SmallHermesValue-inline.h"

#include "llvh/Support/TrailingObjects.h"

#include <algorithm>
#include <limits>
#include <type_traits>
#include <vector>

namespace hermes {
namespace vm {

class ArrayImpl;

/// The attributes of one entry of a SparseArrayStorage: the PropertyFlags that
/// an array element can have, in one byte.
struct SparseEntryFlags {
  /// The element is enumerable.
  uint8_t enumerable : 1;
  /// The element can be written to, if it is a data element.
  uint8_t writable : 1;
  /// The element can be configured.
  uint8_t configurable : 1;
  /// The element is an accessor. Its value is a PropertyAccessor.
  uint8_t accessor : 1;
  /// The entry is not an element any more. Then no other flag is set.
  uint8_t deleted : 1;

  /// Clear all flags on construction.
  SparseEntryFlags()
      : enumerable(0), writable(0), configurable(0), accessor(0), deleted(0) {}

  /// \return the flags of a new element that was added by an assignment: an
  /// enumerable, writable and configurable data element.
  static SparseEntryFlags defaults() {
    return fromPropertyFlags(PropertyFlags::defaultNewNamedPropertyFlags());
  }

  /// \return the flags of \p pf that an entry can have. The others are dropped.
  static SparseEntryFlags fromPropertyFlags(PropertyFlags pf) {
    SparseEntryFlags f{};
    f.enumerable = pf.enumerable;
    f.writable = pf.writable;
    f.configurable = pf.configurable;
    f.accessor = pf.accessor;
    return f;
  }

  /// \return these flags as PropertyFlags. Every other flag is clear,
  /// PropertyFlags::indexed included. The entry must not be deleted.
  PropertyFlags toPropertyFlags() const {
    assert(!deleted && "a deleted entry has no attributes");
    PropertyFlags pf{};
    pf.enumerable = enumerable;
    pf.writable = writable;
    pf.configurable = configurable;
    pf.accessor = accessor;
    return pf;
  }
};

static_assert(
    sizeof(SparseEntryFlags) == 1,
    "SparseEntryFlags must take one byte per entry");
static_assert(
    std::is_trivially_copyable<SparseEntryFlags>::value,
    "SparseEntryFlags are assigned to uninitialized memory");

/// The elements of an array in sparse mode: a hash map from the index of an
/// element, its key, to its attributes and value.
///
/// The entries are in the order in which they were added. As long as each key
/// is the one before it plus one, the position of an entry follows from its
/// key. That is the case for all the elements of an array without holes when it
/// becomes sparse. After the first entry for which it is not, an
/// open-addressing hash table maps the key of each entry to its position. There
/// is at most one entry for a key.
///
/// Erasing an element marks its entry as deleted. The entry keeps its key, its
/// position and its slot in the hash table, so nothing moves, a search never
/// has to step over a freed slot, and adding the element again reuses the
/// entry. Only at the end do deleted entries go away: no search steps over the
/// slot of the entry that was added last, so its slot can be freed, and then
/// that of the one before. The capacity is fixed. When there is no room for
/// another entry, or \c truncate() leaves few elements, the storage is replaced
/// with one that has only the elements.
///
/// Sealing or freezing the array changes only its class, not the attributes
/// here.
///
/// The values, the keys and the flags are parallel arrays, because the GC
/// scans an array of values only.
class SparseArrayStorage final : public VariableSizeRuntimeCell,
                                 private llvh::TrailingObjects<
                                     SparseArrayStorage,
                                     GCSmallHermesValueInLargeObj,
                                     uint32_t,
                                     SparseEntryFlags> {
  friend TrailingObjects;
  friend void SparseArrayStorageBuildMeta(
      const GCCell *cell,
      Metadata::Builder &mb);

 public:
  /// The type of positions, sizes and capacities.
  using size_type = uint32_t;

  /// The VTable of the cells of this class.
  static const VTable vt;

  /// \return the kind of the cells of this class.
  static constexpr CellKind getCellKind() {
    return CellKind::SparseArrayStorageKind;
  }
  /// \return true if \p cell is a SparseArrayStorage.
  static bool classof(const GCCell *cell) {
    return cell->getKind() == getCellKind();
  }

  /// \return the largest capacity that a storage can have: the largest one for
  /// which the size of the cell, aligned for the heap, fits in the uint32_t
  /// that the GC takes.
  static constexpr size_type maxCapacity() {
    constexpr uint64_t maxCellSize =
        std::numeric_limits<uint32_t>::max() / HeapAlign * HeapAlign;
    uint64_t res = 0;
    // For each size of the hash table: the capacity that it allows, which is
    // the inverse of tableSize(), and the capacity that the space it leaves
    // allows.
    for (uint64_t slots = 1;
         sizeof(SparseArrayStorage) + slots * sizeof(uint32_t) < maxCellSize;
         slots *= 2) {
      const uint64_t space =
          maxCellSize - sizeof(SparseArrayStorage) - slots * sizeof(uint32_t);
      res = std::max(res, std::min(slots * 2 / 3, space / kEntrySize));
    }
    return res;
  }

  /// Create an empty storage with room for exactly \p capacity entries.
  /// Throw a RangeError if \p capacity is larger than maxCapacity(), or if the
  /// GC has no room for the cell.
  static CallResult<PseudoHandle<SparseArrayStorage>> create(
      Runtime &runtime,
      size_type capacity);

  /// Replace the full storage \p self of \p owner with one that has only its
  /// elements and room for twice as many, but at most maxCapacity(). So it is
  /// larger, or smaller if most entries are deleted. Store the new one in
  /// \p self and in \p owner. The positions of the elements change.
  /// If this fails, it throws a RangeError and changes nothing.
  static ExecutionStatus grow(
      MutableHandle<SparseArrayStorage> &self,
      Runtime &runtime,
      Handle<ArrayImpl> owner);

  /// Delete the elements of the storage \p self of the array \p owner whose
  /// index is at least \p newLength, from the last one down, until one that is
  /// not configurable. The time depends on the number of elements that this
  /// deletes and of those that were not added in ascending order, but not on
  /// the number of the others. If the latter cost much time in several calls,
  /// sort the entries, so that all are in ascending order. If few elements are
  /// left, replace the storage with a smaller one, which is stored in \p self
  /// and in \p owner, unless the GC has no room for it. The positions of the
  /// elements may change.
  /// \param sealed no element is configurable.
  /// \pre every key is less than \p currentLength, which is greater than
  ///   \p newLength.
  /// \return \p newLength, or 1 + the index of the element that is not
  ///   configurable.
  static uint32_t truncate(
      MutableHandle<SparseArrayStorage> &self,
      Runtime &runtime,
      Handle<ArrayImpl> owner,
      uint32_t newLength,
      uint32_t currentLength,
      bool sealed);

  /// Make room for an element with the key \p key in the storage \p self of
  /// \p owner: call grow() if it is full and has no entry with the key.
  static ExecutionStatus reserve(
      MutableHandle<SparseArrayStorage> &self,
      Runtime &runtime,
      Handle<ArrayImpl> owner,
      uint32_t key) {
    if (LLVM_LIKELY(self->size() < self->capacity()) ||
        self->findEntry(key) != kNoEntry)
      return ExecutionStatus::RETURNED;
    return grow(self, runtime, owner);
  }

  /// \return the number of entries, which includes the deleted ones. The
  /// positions of the entries are the numbers below it.
  size_type size() const {
    return size_.load(std::memory_order_relaxed);
  }

  /// \return the number of elements: the entries that are not deleted.
  size_type numElements() const {
    return numElements_;
  }

  /// \return the number of entries that the storage has room for.
  size_type capacity() const {
    return capacity_;
  }

  /// \return true if the entry at \p pos is deleted.
  bool isDeleted(size_type pos) const {
    assert(pos < size() && "position out of range");
    return entryFlags()[pos].deleted;
  }

  /// \return the key of the entry at \p pos.
  uint32_t key(size_type pos) const {
    assert(pos < size() && "position out of range");
    return keys()[pos];
  }

  /// \return the flags of the entry at \p pos.
  SparseEntryFlags flags(size_type pos) const {
    assert(pos < size() && "position out of range");
    return entryFlags()[pos];
  }

  /// \return the value of the entry at \p pos, which is empty if the entry is
  /// deleted.
  SmallHermesValue value(size_type pos) const {
    assert(pos < size() && "position out of range");
    return values()[pos];
  }

  /// \return the position of the element with the key \p key, or None.
  OptValue<size_type> find(uint32_t key) const {
    const size_type pos = findEntry(key);
    if (pos == kNoEntry || entryFlags()[pos].deleted)
      return llvh::None;
    return pos;
  }

  /// \return the value of the element with the key \p key, or "empty" if there
  ///   is none or it is an accessor.
  SmallHermesValue getData(uint32_t key) const {
    const size_type pos = findEntry(key);
    // The value of a deleted entry is empty.
    if (pos == kNoEntry || LLVM_UNLIKELY(entryFlags()[pos].accessor))
      return SmallHermesValue::encodeEmptyValue();
    return values()[pos];
  }

  /// \return the keys of the elements, in ascending order. If
  ///   \p onlyEnumerable, those of the enumerable elements.
  std::vector<uint32_t> sortedKeys(bool onlyEnumerable) const;

  /// Replace the value of the element at \p pos with \p v.
  void setValue(size_type pos, SmallHermesValue v, GC &gc) {
    assert(!isDeleted(pos) && "the entry must be an element");
    values()[pos].set(v, this, gc);
  }

  /// Replace the flags of the element at \p pos with \p f.
  void setFlags(size_type pos, SparseEntryFlags f) {
    assert(!isDeleted(pos) && "the entry must be an element");
    assert(!f.deleted && "only erase() deletes an element");
    entryFlags()[pos] = f;
  }

  /// Add an element with the key \p key, the flags \p f and the value \p v.
  /// \p key must be an array index, which 0xFFFFFFFF is not, and there must be
  /// no element with it. If the storage is full, it must have a deleted entry
  /// with the key.
  /// This does not allocate, but encoding the value may, so the caller must do
  /// that before it reads the pointer to the storage.
  void insertWithinCapacity(
      uint32_t key,
      SparseEntryFlags f,
      SmallHermesValue v,
      GC &gc);

  /// Delete the element at \p pos. The positions of the others do not change,
  /// but \c size() decreases if this was the last entry.
  void erase(size_type pos, GC &gc) {
    markDeleted(pos, gc);
    dropDeletedAtEnd();
  }

  /// Copy the elements of \p src into this storage, which must be empty and
  /// have room for them.
  void initCopyOf(const SparseArrayStorage *src, GC &gc);

  /// Construct an empty storage. The cell must have been allocated with the
  /// size allocationSize(\p capacity). Only create() should be used.
  explicit SparseArrayStorage(size_type capacity)
      : capacity_(capacity), tableMask_(tableSize(capacity) - 1) {
    std::fill_n(table(), tableSize(capacity), kNoEntry);
  }

  // Only the GC moves and frees cells.
  SparseArrayStorage(const SparseArrayStorage &) = delete;
  void operator=(const SparseArrayStorage &) = delete;
  ~SparseArrayStorage() = delete;

 private:
  /// The size of one entry: a value, a key and the flags.
  static constexpr size_t kEntrySize = sizeof(GCSmallHermesValueInLargeObj) +
      sizeof(uint32_t) + sizeof(SparseEntryFlags);

  /// The smallest capacity that grow() and truncate() choose.
  static constexpr size_type kMinGrownCapacity = 4;

  /// truncate() does not replace a storage with a capacity up to this.
  static constexpr size_type kMaxUnshrunkCapacity = 16;

  /// How many entries truncate() can go over in the time that it takes to sort
  /// one.
  static constexpr uint32_t kSortWork = 16;

  /// What a slot of the hash table has if it does not have the position of an
  /// entry.
  static constexpr size_type kNoEntry = std::numeric_limits<size_type>::max();

  /// The number of entries. The GC scans values()[0, size_), so a value must be
  /// written before the store of a size_ that includes it. The last entry is
  /// not deleted.
  AtomicIfConcurrentGC<size_type> size_{0};
  /// The number of entries that are not deleted.
  size_type numElements_{0};
  /// The number of entries that the cell has room for.
  const size_type capacity_;
  /// The number of slots in the hash table, a power of two, minus one.
  const uint32_t tableMask_;
  /// The key of the entry at 0, if there is one.
  uint32_t firstKey_{0};
  /// The keys of this many entries, starting with the first one, are
  /// consecutive: the entry at each such position has the key
  /// firstKey_ + position. These are the entries that are not in the hash
  /// table.
  size_type numConsecutive_{0};
  /// The keys of this many entries, starting with the first one, are in
  /// ascending order. This includes the consecutive ones.
  size_type numAscending_{0};
  /// How many entries or indices truncate() has gone over because there are
  /// entries that are not in ascending order, since it last sorted them.
  uint64_t truncateWork_{0};
  // Followed by the trailing arrays. The values, the keys and the flags have
  // capacity_ elements each, of which the first size_ are initialized. The hash
  // table has tableMask_ + 1 slots, all of them initialized. It follows the
  // keys in the same trailing array.
  //   GCSmallHermesValueInLargeObj values[];
  //   uint32_t keys[]; // All different.
  //   uint32_t table[]; // The position of an entry after the consecutive
  //                     // ones, or kNoEntry.
  //   SparseEntryFlags entryFlags[];

  /// \return the number of slots in the hash table of a storage with room for
  /// \p capacity entries: the smallest power of two that is at least 1.5 times
  /// as large. At least one slot is always free, where a search ends.
  static constexpr uint32_t tableSize(size_type capacity) {
    const uint64_t minSlots = uint64_t{capacity} + (uint64_t{capacity} + 1) / 2;
    uint64_t slots = 1;
    while (slots < minSlots)
      slots *= 2;
    return slots;
  }

  /// \return the size in bytes of a cell with room for \p capacity entries,
  /// which must be at most maxCapacity().
  static constexpr size_t allocationSize(size_type capacity) {
    return totalSizeToAlloc<
        GCSmallHermesValueInLargeObj,
        uint32_t,
        SparseEntryFlags>(capacity, capacity + tableSize(capacity), capacity);
  }

  /// \return the first slot of the hash table for \p key, before it is masked.
  /// This is the finalizer of MurmurHash3. Each bit of the key affects all
  /// bits, because the keys of an array may be multiples of any number.
  static uint32_t hashKey(uint32_t key) {
    key ^= key >> 16;
    key *= 0x85ebca6b;
    key ^= key >> 13;
    key *= 0xc2b2ae35;
    key ^= key >> 16;
    return key;
  }

  /// \return the position of the entry with the key \p key, deleted or not, or
  /// kNoEntry.
  size_type findEntry(uint32_t key) const {
    if (const size_type pos = key - firstKey_; pos < numConsecutive_)
      return pos;
    return const_cast<SparseArrayStorage *>(this)->findSlot(key);
  }

  /// \return the slot of the hash table with the position of the entry with the
  /// key \p key, or, if there is none, the free slot for it. The entry must not
  /// be a consecutive one.
  uint32_t &findSlot(uint32_t key) {
    uint32_t *const slots = table();
    const uint32_t *const entryKeys = keys();
    for (uint32_t i = hashKey(key);; ++i) {
      uint32_t &slot = slots[i & tableMask_];
      if (slot == kNoEntry || entryKeys[slot] == key)
        return slot;
    }
  }

  /// Add an entry after the others, but not to the hash table. There must be
  /// room for the entry, and none with the key \p key.
  void append(uint32_t key, SparseEntryFlags f, SmallHermesValue v, GC &gc);

  /// Mark the element at \p pos as deleted.
  void markDeleted(size_type pos, GC &gc);

  /// Remove the deleted entries after the last element. Each entry is removed
  /// only once, so the time for this is part of the time for adding it.
  void dropDeletedAtEnd();

  /// The part of \c truncate() that marks the elements as deleted, by looking
  /// up each index that goes away.
  /// \return what \c truncate() returns.
  uint32_t markDeletedByIndex(
      uint32_t newLength,
      uint32_t currentLength,
      bool sealed,
      GC &gc);

  /// The same, by going over the entries: the ascending ones that go away, and
  /// all of the others.
  uint32_t markDeletedByEntry(uint32_t newLength, bool sealed, GC &gc);

  /// \return whether the last \p num ascending entries are deleted, and \p num
  ///   is not 0.
  bool canDropAscending(size_type num) const;

  /// Take out the elements at \p from and after it, drop the deleted entries
  /// that are at the end then, and add the elements again in ascending order.
  void sortFrom(size_type from, GC &gc);

  /// Allocate an empty storage, like \c create().
  /// \return nullptr if the GC has no room for the cell.
  static SparseArrayStorage *tryCreate(Runtime &runtime, size_type capacity);

  /// Copy the elements of the storage \p self of \p owner into \p newStorage,
  /// which must be empty, and store that in \p self and in \p owner.
  static void replace(
      MutableHandle<SparseArrayStorage> &self,
      Runtime &runtime,
      Handle<ArrayImpl> owner,
      SparseArrayStorage *newStorage);

  /// Throw a RangeError that says that a storage with \p capacity entries
  /// cannot be allocated.
  /// \return ExecutionStatus::EXCEPTION.
  static ExecutionStatus throwAllocationFailure(
      Runtime &runtime,
      size_type capacity);

  /// \return the array of values.
  /// @{
  GCSmallHermesValueInLargeObj *values() {
    return getTrailingObjects<GCSmallHermesValueInLargeObj>();
  }
  const GCSmallHermesValueInLargeObj *values() const {
    return getTrailingObjects<GCSmallHermesValueInLargeObj>();
  }
  /// @}

  /// \return the array of keys.
  /// @{
  uint32_t *keys() {
    return getTrailingObjects<uint32_t>();
  }
  const uint32_t *keys() const {
    return getTrailingObjects<uint32_t>();
  }
  /// @}

  /// \return the hash table.
  /// @{
  uint32_t *table() {
    return keys() + capacity_;
  }
  const uint32_t *table() const {
    return keys() + capacity_;
  }
  /// @}

  /// \return the array of flags.
  /// @{
  SparseEntryFlags *entryFlags() {
    return getTrailingObjects<SparseEntryFlags>();
  }
  const SparseEntryFlags *entryFlags() const {
    return getTrailingObjects<SparseEntryFlags>();
  }
  /// @}

  /// The lengths of the trailing arrays that have another one after them, for
  /// TrailingObjects.
  /// @{
  size_t numTrailingObjects(OverloadToken<GCSmallHermesValueInLargeObj>) const {
    return capacity_;
  }
  size_t numTrailingObjects(OverloadToken<uint32_t>) const {
    return size_t{capacity_} + tableMask_ + 1;
  }
  /// @}

  /// Dummy function for static asserts that need private members.
  static void staticAsserts();
};

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_SPARSEARRAYSTORAGE_H
