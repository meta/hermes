/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_CELLKIND_H
#define HERMES_VM_CELLKIND_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace hermes {
namespace vm {

/// Define all cell kinds known to the garbage collector.
enum class CellKind : uint8_t {
#define CELL_KIND(name) name##Kind,
#define SHARED_CELL_KIND(name) name##Kind,
#define CELL_RANGE(rangeName, first, last) \
  rangeName##Kind_first = first##Kind, rangeName##Kind_last = last##Kind,
#include "hermes/VM/CellKinds.def"
};

// Verify the following order of consecutive ranges:
// [CallableUnknownMakesThis, CallableMakesThis, CallableExpectsThis]
static_assert(
    ((int)CellKind::CallableUnknownMakesThisKind_last + 1) ==
    (int)CellKind::CallableMakesThisKind_first);
static_assert(
    ((int)CellKind::CallableMakesThisKind_last + 1) ==
    (int)CellKind::CallableExpectsThisKind_first);
// Verify that these callable ranges cover the entire callable range.
static_assert(
    CellKind::CallableKind_first ==
    CellKind::CallableUnknownMakesThisKind_first);
static_assert(
    CellKind::CallableKind_last == CellKind::CallableExpectsThisKind_last);
// We need the CallableExpectsThisKind range to end as the last CellKind, so we
// can very efficiently check that a given CellKind comes from this range.
static_assert(
    CellKind::CallableExpectsThisKind_last == CellKind::AllCellsKind_last);

/// \return the number of kinds from \p first to \p last, both included.
constexpr int numCellKinds(CellKind first, CellKind last) {
  return (int)last - (int)first + 1;
}

// In Release builds for x86-64, clang was observed to take one more instruction
// to test for a range of two or four kinds, if the range begins with a multiple
// of its size and the kind is still needed after the test. The assertions below
// check the sizes and the first numbers of the ranges for which that matters.
// If one on ArrayImpl fails, see the comment on JSCallSite in CellKinds.def. If
// one on the callables fails, see the comment on the placeholders there. They
// explain the reason, and what to change.
static_assert(
    numCellKinds(CellKind::ArrayImplKind_first, CellKind::ArrayImplKind_last) ==
        2,
    "ArrayImpl must have two kinds, or its first number must be "
    "checked again: see JSCallSite in CellKinds.def");
static_assert(
    (int)CellKind::ArrayImplKind_first % 2 == 1,
    "ArrayImpl must begin with an odd number, for a shorter range test: "
    "see JSCallSite in CellKinds.def");
static_assert(
    numCellKinds(
        CellKind::CallableUnknownMakesThisKind_first,
        CellKind::CallableUnknownMakesThisKind_last) == 2,
    "CallableUnknownMakesThis must have two kinds, or its first number must be "
    "checked again: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    (int)CellKind::CallableUnknownMakesThisKind_first % 2 == 1,
    "CallableUnknownMakesThis must begin with an odd number, for a shorter "
    "range test: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    numCellKinds(
        CellKind::NativeFunctionKind_first,
        CellKind::NativeFunctionKind_last) == 4,
    "NativeFunction must have four kinds, or its first number must be "
    "checked again: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    (int)CellKind::NativeFunctionKind_first % 4 == 2,
    "NativeFunction must begin with a number that is 2 modulo 4, for a shorter "
    "range test: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    numCellKinds(
        CellKind::CodeBlockFunctionKind_first,
        CellKind::CodeBlockFunctionKind_last) == 2,
    "CodeBlockFunction must have two kinds, or its first number must be "
    "checked again: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    (int)CellKind::CodeBlockFunctionKind_first % 2 == 1,
    "CodeBlockFunction must begin with an odd number, for a shorter range "
    "test: see CallableAlignPlaceholder1 in CellKinds.def");
// This range begins with the last kind of CodeBlockFunction, so one of the two
// begins with an even number. It is this one, because it is the last range, and
// a test for it can be a single comparison.
static_assert(
    numCellKinds(
        CellKind::CallableExpectsThisKind_first,
        CellKind::CallableExpectsThisKind_last) == 2,
    "CallableExpectsThis must have two kinds, or its first number must be "
    "checked again: see CallableAlignPlaceholder1 in CellKinds.def");
static_assert(
    (int)CellKind::CallableExpectsThisKind_first % 2 == 0,
    "CallableExpectsThis must begin with an even number, so that "
    "CodeBlockFunction begins with an odd one: "
    "see CallableAlignPlaceholder1 in CellKinds.def");

/// \return true if the specified kind \p value is in the inclusive range
/// between \p from and \p to.
constexpr bool kindInRange(CellKind value, CellKind from, CellKind to) {
  return value >= from && value <= to;
}

/// \return whether \p kind belongs to a cell in the shared heap.
constexpr bool isSharedCellKind(CellKind kind) {
  return kindInRange(
      kind, CellKind::SharedCellKind_first, CellKind::SharedCellKind_last);
}

/// \return whether \p kind is a placeholder, which no cell may have. The
/// comment in CellKinds.def explains what the placeholders are for.
constexpr bool isPlaceholderCellKind(CellKind kind) {
  return kindInRange(
      kind,
      CellKind::CallableAlignPlaceholderKind_first,
      CellKind::CallableAlignPlaceholderKind_last);
}

/// \return whether a sequence of CellKinds is contiguous ascending
/// (like 3, 4, 5, 6).
constexpr bool cellKindsContiguousAscending(CellKind v1, CellKind v2) {
  using raw_t = typename std::underlying_type<CellKind>::type;
  return static_cast<raw_t>(v1) + 1 == static_cast<raw_t>(v2);
}

template <typename... T>
constexpr bool
cellKindsContiguousAscending(CellKind v1, CellKind v2, T... rest) {
  return cellKindsContiguousAscending(v1, v2) &&
      cellKindsContiguousAscending(v2, rest...);
}

const char *cellKindStr(CellKind kind);

/// Count of all CELL_KINDs. This does not include SHARED_CELL_KIND since shared
/// cells will not have VTable, Metadata, etc.
static constexpr size_t kNumCellKinds = 0
#define CELL_KIND(name) +1
#include "hermes/VM/CellKinds.def"
    ;

/// Shared kinds must be put after every normal cell kind.
static_assert(
    static_cast<size_t>(CellKind::SharedCellKind_first) == kNumCellKinds,
    "New shared cell kind must be put after all normal cell kinds");

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_CELLKIND_H
