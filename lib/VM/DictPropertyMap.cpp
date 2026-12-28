/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define DEBUG_TYPE "vm"
#include "hermes/VM/DictPropertyMap.h"
#include "hermes/Support/Statistic.h"
#include "hermes/VM/SymbolID-inline.h"

namespace hermes {
namespace vm {

struct DictPropertyMap::detail {
  static constexpr size_type kMaxCapacity =
      hermes::vm::detail::DPMHashPair::maxDescIndex();
  // Ensure that it is safe to double capacities without checking for
  // overflow until we exceed kMaxCapacity.
  static_assert(
      kMaxCapacity < (1u << 31),
      "kMaxCapacity is unrealistically large");
  static_assert(
      constApproxAllocSize64(kMaxCapacity) <=
          std::numeric_limits<size_type>::max(),
      "Maximum capacity should not make the allocation size overflow");
};

const VTable DictPropertyMap::vt{
    CellKind::DictPropertyMapKind,
    0,
    /* allowLargeAlloc */ true};

void DictPropertyMapBuildMeta(const GCCell *cell, Metadata::Builder &mb) {
  const auto *self = static_cast<const DictPropertyMap *>(cell);
  mb.setVTable(&DictPropertyMap::vt);
  mb.addArray(
      &self->getDescriptorPairs()->first,
      &self->numDescriptors_,
      sizeof(DictPropertyMap::DescriptorPair));
}

CallResult<PseudoHandle<DictPropertyMap>> DictPropertyMap::create(
    Runtime &runtime,
    size_type capacity) {
  if (LLVM_UNLIKELY(capacity > getMaxCapacity())) {
    return runtime.raiseRangeError(
        TwineChar16("Property storage exceeds ") + getMaxCapacity() +
        " properties");
  }
  size_type hashCapacity = calcHashCapacity(capacity);
  auto *cell = runtime.makeAVariable<
      DictPropertyMap,
      HasFinalizer::No,
      LongLived::No,
      CanBeLarge::Yes,
      MayFail::Yes>(
      allocationSize(capacity, hashCapacity), capacity, hashCapacity);
  if (LLVM_UNLIKELY(!cell)) {
    return runtime.raiseRangeError(
        TwineChar16("Property storage with capacity ") + capacity +
        " fails to allocate");
  }
  return createPseudoHandle(cell);
}

ExecutionStatus DictPropertyMap::grow(
    MutableHandle<DictPropertyMap> selfHandleRef,
    Runtime &runtime,
    size_type newCapacity) {
  auto res = create(runtime, newCapacity);
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  auto *newSelf = res->get();
  auto *self = *selfHandleRef;

  selfHandleRef.set(newSelf);

  auto *dst = newSelf->getDescriptorPairs();
  size_type count = 0;

  for (auto *src = self->getDescriptorPairs(),
            *e = src + self->numDescriptors_.load(std::memory_order_relaxed);
       src != e;
       ++src) {
    if (src->first.isInvalid())
      continue;

    const SymbolID key = src->first;

    // The new property map doesn't have any valid symbols in it yet, use a
    // constructor instead of assignment to avoid an invalid write barrier.
    new (&dst->first) GCSymbolID(key);
    dst->second = src->second;

    auto result = lookupEntryFor(newSelf, key);
    assert(!result.first && "found duplicate entry while growing");
    result.second->setDescIndex(count, key);

    ++dst;
    ++count;
  }

  assert(
      count == self->numProperties_ && "numProperties mismatch when growing");

  newSelf->numProperties_ = count;

  // Transfer the deleted list to the new instance.
  auto deletedIndex = self->deletedListHead_;
  if (deletedIndex != END_OF_LIST) {
    newSelf->deletedListHead_ = count;
    newSelf->deletedListSize_ = self->deletedListSize_;

    do {
      const auto *src = self->getDescriptorPairs() + deletedIndex;
      assert(
          src->first == SymbolID::deleted() &&
          "pair in the deleted list is not marked as deleted");

      // The new property map doesn't have any valid symbols in it yet, use a
      // constructor instead of assignment to avoid an invalid write barrier.
      new (&dst->first) GCSymbolID(SymbolID::deleted());
      dst->second.slot = src->second.slot;

      deletedIndex = getNextDeletedIndex(src);
      setNextDeletedIndex(
          dst, deletedIndex != END_OF_LIST ? count + 1 : END_OF_LIST);

      ++dst;
      ++count;
    } while (deletedIndex != END_OF_LIST);
  }

  newSelf->numDescriptors_.store(count, std::memory_order_release);
  assert(count <= newSelf->descriptorCapacity_);
  return ExecutionStatus::RETURNED;
}

CallResult<PseudoHandle<DictPropertyMap>> DictPropertyMap::copyWithCapacity(
    Handle<DictPropertyMap> self,
    Runtime &runtime,
    size_type capacity) {
  assert(capacity >= self->size() && "the properties don't fit");
  assert(
      self->size() == self->numDescriptors_.load(std::memory_order_relaxed) &&
      "the map has deleted entries");

  struct : public Locals {
    PinnedValue<DictPropertyMap> copy;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  // grow() only reads the original map. It writes the new one to the handle.
  lv.copy = *self;
  if (LLVM_UNLIKELY(
          grow(lv.copy, runtime, capacity) == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  return createPseudoHandle(*lv.copy);
}

ExecutionStatus DictPropertyMap::growForAdd(
    MutableHandle<DictPropertyMap> selfHandleRef,
    Runtime &runtime) {
  auto *self = *selfHandleRef;
  assert(
      self->numDescriptors_.load(std::memory_order_relaxed) ==
          self->descriptorCapacity_ &&
      "the map still has room");

  size_type newCapacity;
  if (self->numProperties_ == self->descriptorCapacity_) {
    // Double the new capacity, up to kMaxCapacity. However make sure that
    // we try to allocate at least one extra property. If we are already
    // exactly at kMaxCapacity, there is nothing we can do, so grow() will
    // simply fail.
    newCapacity = self->numProperties_ * 2;
    if (newCapacity > getMaxCapacity())
      newCapacity =
          std::max(toRValue(getMaxCapacity()), self->numProperties_ + 1);
  } else {
    // Calculate the new capacity to be exactly as much as we need to
    // accommodate the deleted list plus one extra property. It it happens
    // to exceed kMaxCapacity, there is nothing we can do, so grow() will
    // raise an exception.
    newCapacity = self->numProperties_ + 1 + self->deletedListSize_;
  }

  return grow(selfHandleRef, runtime, newCapacity);
}

ExecutionStatus DictPropertyMap::reserveForAdd(
    MutableHandle<DictPropertyMap> selfHandleRef,
    Runtime &runtime) {
  auto *self = *selfHandleRef;
  if (self->numDescriptors_.load(std::memory_order_relaxed) !=
      self->descriptorCapacity_)
    return ExecutionStatus::RETURNED;
  return growForAdd(selfHandleRef, runtime);
}

inline NamedPropertyDescriptor *DictPropertyMap::appendDescriptor(
    DictPropertyMap *self,
    Runtime &runtime,
    HashPair *hashPair,
    size_type numDescriptors,
    SymbolID id) {
  ++self->numProperties_;
  if (hashPair->isDeleted())
    self->decDeletedHashCount();

  hashPair->setDescIndex(numDescriptors, id);

  auto *descPair = self->getDescriptorPairs() + numDescriptors;

  descPair->first.set(id, runtime.getHeap());
  self->numDescriptors_.fetch_add(1, std::memory_order_acq_rel);

  return &descPair->second;
}

CallResult<std::pair<NamedPropertyDescriptor *, bool>>
DictPropertyMap::findOrAdd(
    MutableHandle<DictPropertyMap> selfHandleRef,
    Runtime &runtime,
    SymbolID id) {
  auto *self = *selfHandleRef;
  auto numDescriptors = self->numDescriptors_.load(std::memory_order_relaxed);
  auto found = lookupEntryFor(self, id);
  if (found.first) {
    return std::make_pair(
        &self->getDescriptorPairs()[found.second->getDescIndex()].second,
        false);
  }

  // We want to grow the hash table if the number of occupied hash entries
  // exceeds 75% of capacity or if the descriptor array is full. Since the
  // capacity of the table is 4/3 of the capacity of the descriptor array, it is
  // sufficient to only check for the latter.

  if (numDescriptors == self->descriptorCapacity_) {
    if (LLVM_UNLIKELY(
            growForAdd(selfHandleRef, runtime) == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }

    self = *selfHandleRef;
    numDescriptors = self->numDescriptors_.load(std::memory_order_relaxed);

    found = lookupEntryFor(self, id);
  }

  auto *desc =
      appendDescriptor(self, runtime, found.second, numDescriptors, id);
  return std::make_pair(desc, true);
}

bool DictPropertyMap::addNewWithinCapacity(
    DictPropertyMap *self,
    Runtime &runtime,
    SymbolID id,
    NamedPropertyDescriptor desc) {
  auto found = lookupEntryFor(self, id);
  assert(!found.first && "direct add of a property that exists");

  auto numDescriptors = self->numDescriptors_.load(std::memory_order_relaxed);
  if (LLVM_UNLIKELY(numDescriptors == self->descriptorCapacity_))
    return false;

  *appendDescriptor(self, runtime, found.second, numDescriptors, id) = desc;
  return true;
}

void DictPropertyMap::erase(
    DictPropertyMap *self,
    Runtime &runtime,
    PropertyPos pos) {
  auto *hashPair = self->getHashPairs() + pos.hashPairIndex;
  auto descIndex = hashPair->getDescIndex();
  assert(
      descIndex < self->numDescriptors_.load(std::memory_order_relaxed) &&
      "descriptor index out of range");

  auto *descPair = self->getDescriptorPairs() + descIndex;
  assert(
      descPair->first != SymbolID::empty() &&
      "accessing deleted descriptor pair");

  hashPair->setDeleted();
  descPair->first.set(SymbolID::deleted(), runtime.getHeap());
  // Add the descriptor to the deleted list.
  setNextDeletedIndex(descPair, self->deletedListHead_);
  self->deletedListHead_ = descIndex;
  ++self->deletedListSize_;

  assert(self->numProperties_ != 0 && "num properties out of sync");
  --self->numProperties_;
  self->incDeletedHashCount();
}

SlotIndex DictPropertyMap::allocatePropertySlot(
    DictPropertyMap *self,
    Runtime &runtime) {
  // If there are no deleted properties, the number of properties corresponds
  // exactly to the number of slots.
  if (self->deletedListHead_ == END_OF_LIST)
    return self->numProperties_;

  auto *deletedPair = self->getDescriptorPairs() + self->deletedListHead_;
  assert(
      deletedPair->first == SymbolID::deleted() &&
      "Head of deleted list is not deleted");

  // Remove the first element from the deleted list.
  self->deletedListHead_ = getNextDeletedIndex(deletedPair);
  --self->deletedListSize_;

  // Mark the pair as "invalid" instead of "deleted".
  // No need for symbol write barrier because the previous value was deleted.
  new (&deletedPair->first) GCSymbolID(SymbolID::empty());

  return deletedPair->second.slot;
}

void DictPropertyMap::dump() {
  auto &OS = llvh::errs();

  OS << "DictPropertyMap:" << getDebugAllocationId() << "\n";
  OS << "  HashPairs[" << hashCapacity_ << "]:\n";
  for (unsigned i = 0; i < hashCapacity_; ++i) {
    auto *pair = getHashPairs() + i;
    if (pair->isValid()) {
      OS << "    " << pair->getDescIndex() << "\n";
    } else if (pair->isEmpty()) {
      OS << "    (empty)\n";
    } else {
      assert(pair->isDeleted());
      OS << "    (deleted)\n";
    }
  }
  OS << "  Descriptors[" << descriptorCapacity_ << "]:\n";
  for (unsigned i = 0; i < descriptorCapacity_; ++i) {
    auto *pair = getDescriptorPairs() + i;
    OS << "    (" << pair->first << ", " << "(slot=" << pair->second.slot
       << "))\n";
  }
}

} // namespace vm
} // namespace hermes

#undef DEBUG_TYPE
