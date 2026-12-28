/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_JSLIB_JSONKEYPREDICTOR_H
#define HERMES_VM_JSLIB_JSONKEYPREDICTOR_H

#include "hermes/VM/ArrayStorage.h"
#include "hermes/VM/Runtime.h"
#include "hermes/VM/SymbolID.h"

#include <cstring>
#include <optional>
#include <vector>

namespace hermes {
namespace vm {

/// Counters of one JSONKeyPredictor, for tests.
struct JSONKeyPredictionStats {
  /// Lookups that returned the recorded key's symbol.
  uint32_t hits = 0;
  /// Lookups that did not.
  uint32_t misses = 0;
  /// The number of depth rows of slots created.
  uint32_t rows = 0;
};

/// Predicts the keys of a JSON text from the previous key seen at the same
/// slot during one parse. A slot is a (depth, position) pair: depth 1 to
/// kMaxDepth, position 0 to kNumPositions - 1. Each slot holds a pointer into
/// the input to the recorded key's first code unit, the key's length, and its
/// SymbolID. The input must not move while the predictor is in use.
///
/// Slots are created by depth row, on demand: ensureRow gives a depth its
/// row of kNumPositions slots, so a parse whose keys are all at one depth
/// allocates one row.
///
/// The SymbolIDs are kept in an ArrayStorage rooted by the caller: enable
/// takes a handle to a PinnedValue the caller owns, so a collection cannot
/// free them; an empty slot holds an empty value. The predictor owns no
/// Locals and allocates nothing until ensureRow.
///
/// \tparam CharT the code unit type of the input: char (ASCII) or char16_t
///   (UTF-16).
template <typename CharT>
class JSONKeyPredictor {
 public:
  /// The number of depths with slots; depth 0 has none.
  static constexpr uint32_t kMaxDepth = 16;
  /// The number of positions with slots at each depth.
  static constexpr uint32_t kNumPositions = 32;
  /// The fewest code units an input needs for prediction to run: a shorter
  /// input holds too few repeated keys to pay for any slot storage.
  static constexpr uint32_t kMinInputLength = 256;

  /// A predictor that is not enabled. Allocates nothing and sets up no
  /// state until enable.
  JSONKeyPredictor() = default;

  /// Not copyable: the slots point into one parse's input.
  JSONKeyPredictor(const JSONKeyPredictor &) = delete;
  /// Not assignable: the slots point into one parse's input.
  JSONKeyPredictor &operator=(const JSONKeyPredictor &) = delete;

  /// \return whether (\p depth, \p pos) is a slot.
  static bool inBounds(uint32_t depth, uint32_t pos) {
    return depth >= 1 && depth <= kMaxDepth && pos < kNumPositions;
  }

  /// \return whether prediction is eligible.
  bool isEnabled() const {
    return state_.has_value();
  }

  /// Make prediction eligible for the rest of the parse, keeping the slots'
  /// SymbolIDs in \p symbols, whose value the first ensureRow replaces. The
  /// slot \p symbols views must outlive every later call to ensureRow,
  /// lookup and record. Does nothing if prediction is already eligible.
  void enable(MutableHandle<ArrayStorage> symbols) {
    if (!state_)
      state_.emplace(symbols);
  }

  /// Look up the key at \p cur in the slot (\p depth, \p pos). It hits when
  /// the slot holds a key of length n, at least n + 2 code units remain
  /// before \p end, \p cur holds `"`, the n recorded code units and `"`.
  /// Nothing at or past \p end is read. Counts the hit or miss.
  /// Requires that prediction is enabled and the slot is in bounds.
  /// \return the code units consumed (n + 2) and set \p sym on a hit; 0 on a
  ///   miss, including when \p depth has no row or the slot is empty.
  uint32_t lookup(
      uint32_t depth,
      uint32_t pos,
      const CharT *cur,
      const CharT *end,
      SymbolID *sym);

  /// Create the row of \p depth, a depth with slots, if it does not exist.
  /// The row is published only after the storage grew; on an exception
  /// nothing changes. Requires that prediction is enabled. Can allocate.
  ExecutionStatus ensureRow(Runtime &runtime, uint32_t depth);

  /// Record in the slot (\p depth, \p pos) the key of \p len code units at
  /// \p start, which must contain no escape, and its symbol \p sym, replacing
  /// what the slot held. Requires an in-bounds slot whose depth has a row.
  /// Allocates nothing.
  void record(
      Runtime &runtime,
      uint32_t depth,
      uint32_t pos,
      const CharT *start,
      uint32_t len,
      SymbolID sym);

  /// \return the counters; all zero if prediction never became eligible.
  const JSONKeyPredictionStats &stats() const {
    return state_ ? state_->stats : kNoStats;
  }

 private:
  /// The part of a slot that is not a GC value.
  struct Slot {
    /// The first code unit of the recorded key in the input; null if the slot
    /// is empty.
    const CharT *start;
    /// The number of code units in the recorded key.
    uint32_t len;
  };

  /// \return the index of slot \p pos in row \p row (1-based).
  static uint32_t slotIndex(uint32_t row, uint32_t pos) {
    return (row - 1) * kNumPositions + pos;
  }

  /// The counters of a predictor that never became eligible.
  static constexpr JSONKeyPredictionStats kNoStats{};

  /// Everything a predictor needs once prediction is eligible, set up by
  /// enable, so that a parse that never predicts pays for none of it.
  class State {
   public:
    /// Keep the SymbolIDs in the caller's rooted slot \p symbols.
    explicit State(MutableHandle<ArrayStorage> symbols) : symbols(symbols) {}

    /// The caller's rooted slot for the SymbolID storage: the SymbolID of
    /// each slot at the slot's index, once the first row is created.
    MutableHandle<ArrayStorage> symbols;

    /// The pointer and length of each slot, at the slot's index; one entry
    /// per entry of the SymbolID storage.
    std::vector<Slot> slots;

    /// The row of each depth (index depth - 1), numbered from 1; 0 if the
    /// depth has no row.
    uint8_t rowOf[kMaxDepth] = {};

    /// The counters.
    JSONKeyPredictionStats stats;
  };

  /// The state, present once prediction is eligible.
  std::optional<State> state_;
};

template <typename CharT>
uint32_t JSONKeyPredictor<CharT>::lookup(
    uint32_t depth,
    uint32_t pos,
    const CharT *cur,
    const CharT *end,
    SymbolID *sym) {
  assert(isEnabled() && "prediction is not enabled");
  assert(inBounds(depth, pos) && "slot out of bounds");
  State &st = *state_;
  if (uint32_t row = st.rowOf[depth - 1]) {
    uint32_t idx = slotIndex(row, pos);
    const Slot &slot = st.slots[idx];
    size_t len = slot.len;
    if (slot.start && (size_t)(end - cur) >= len + 2 && cur[0] == '"' &&
        cur[len + 1] == '"' &&
        std::memcmp(cur + 1, slot.start, len * sizeof(CharT)) == 0) {
      *sym = st.symbols->at(idx).getSymbol();
      ++st.stats.hits;
      return slot.len + 2;
    }
  }
  ++st.stats.misses;
  return 0;
}

template <typename CharT>
ExecutionStatus JSONKeyPredictor<CharT>::ensureRow(
    Runtime &runtime,
    uint32_t depth) {
  assert(isEnabled() && "prediction is not enabled");
  assert(inBounds(depth, 0) && "depth out of bounds");
  State &st = *state_;
  if (LLVM_LIKELY(st.rowOf[depth - 1]))
    return ExecutionStatus::RETURNED;
  uint32_t newSize = (st.stats.rows + 1) * kNumPositions;
  if (st.stats.rows == 0) {
    auto res = ArrayStorage::create(runtime, newSize, newSize);
    if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    st.symbols = vmcast<ArrayStorage>(*res);
  } else {
    // Replaces the storage when it is full, copying the earlier rows.
    if (LLVM_UNLIKELY(
            ArrayStorage::resize(st.symbols, runtime, newSize) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }
  st.slots.resize(newSize, Slot{nullptr, 0});
  st.rowOf[depth - 1] = (uint8_t)++st.stats.rows;
  return ExecutionStatus::RETURNED;
}

template <typename CharT>
void JSONKeyPredictor<CharT>::record(
    Runtime &runtime,
    uint32_t depth,
    uint32_t pos,
    const CharT *start,
    uint32_t len,
    SymbolID sym) {
  assert(isEnabled() && "prediction is not enabled");
  assert(inBounds(depth, pos) && "slot out of bounds");
  State &st = *state_;
  assert(st.rowOf[depth - 1] && "the depth has no row");
  assert(start && "a recorded key needs its code units");
  uint32_t idx = slotIndex(st.rowOf[depth - 1], pos);
  st.slots[idx] = Slot{start, len};
  st.symbols->set(idx, HermesValue::encodeSymbolValue(sym), runtime.getHeap());
}

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_JSLIB_JSONKEYPREDICTOR_H
