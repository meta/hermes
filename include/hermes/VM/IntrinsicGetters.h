/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_INTRINSICGETTERS_H
#define HERMES_VM_INTRINSICGETTERS_H

#include "hermes/Support/OptValue.h"
#include "hermes/VM/CellKind.h"
#include "hermes/VM/HermesValue.h"
#include "hermes/VM/SymbolID.h"

#include <cstdint>

namespace hermes {
namespace vm {

class JSObject;
class Runtime;

/// A group of intrinsic getters whose reads may skip the getter call while
/// the realm's prototypes still hold the original getters. Each group is
/// validated as a whole (see intrinsicGetterGroupValid).
enum class IntrinsicGetterGroup : uint8_t {
  /// `length`, `byteLength`, `byteOffset` on %TypedArray%.prototype, with
  /// none of them shadowed on the 12 per-kind prototypes.
  TypedArray,
  /// `byteLength` on ArrayBuffer.prototype.
  ArrayBuffer,
  /// `byteLength`, `byteOffset` on DataView.prototype.
  DataView,
  /// `size` on Map.prototype.
  Map,
  /// `size` on Set.prototype.
  Set,
  /// The number of groups.
  _count
};

/// \return true if group \p g is valid at the current parent cache epoch:
/// each holder has an own accessor of each of the group's names whose
/// getter is the original native getter, and (TypedArray only) each
/// per-kind prototype has none of the names and %TypedArray%.prototype as
/// its parent. Revalidates at most once per epoch; never allocates and is
/// not a GC safepoint.
bool intrinsicGetterGroupValid(Runtime &runtime, IntrinsicGetterGroup g);

/// What served a read that tryGetIntrinsicGetter() answered.
struct IntrinsicGetterHit {
  /// The group of the getter whose call was skipped.
  IntrinsicGetterGroup group;
  /// The receiver's cell kind (for typed arrays, which of the 12 kinds).
  CellKind kind;
};

/// The out-of-line body of tryGetIntrinsicGetter (IntrinsicGetters-inline.h),
/// which calls it only for a receiver whose cell kind is in
/// [kIntrinsicGetterKindFirst, kIntrinsicGetterKindLast]; it accepts any
/// receiver. Read the property \p name of \p obj without calling its
/// getter, if \p obj is an instance of one of the intrinsic getter groups'
/// root classes (an ordinary instance with the realm's prototype as its
/// parent and no own properties of the group's names), \p name is one of
/// that group's names, and the group is valid. The read must be one whose
/// getter would run with \p obj as `this`. Never allocates, is not a GC
/// safepoint and does not throw.
/// \return the value the getter would return, and describe the read in
///   \p hit if it is not null; or None, including where the getter would
///   throw (a DataView on a detached buffer).
OptValue<HermesValue> tryGetIntrinsicGetterSlow(
    Runtime &runtime,
    JSObject *obj,
    SymbolID name,
    IntrinsicGetterHit *hit);

/// The first cell kind of the range that holds every receiver kind of the
/// intrinsic getter groups: JSArrayBuffer, JSDataView, the typed arrays,
/// JSSet and JSMap. The range also holds JSArrayIterator, which
/// tryGetIntrinsicGetterSlow rejects.
constexpr CellKind kIntrinsicGetterKindFirst = CellKind::JSArrayBufferKind;
/// The last cell kind of that range.
constexpr CellKind kIntrinsicGetterKindLast = CellKind::JSMapKind;

static_assert(
    kindInRange(
        CellKind::JSDataViewKind,
        kIntrinsicGetterKindFirst,
        kIntrinsicGetterKindLast) &&
        kindInRange(
            CellKind::TypedArrayBaseKind_first,
            kIntrinsicGetterKindFirst,
            kIntrinsicGetterKindLast) &&
        kindInRange(
            CellKind::TypedArrayBaseKind_last,
            kIntrinsicGetterKindFirst,
            kIntrinsicGetterKindLast) &&
        kindInRange(
            CellKind::JSSetKind,
            kIntrinsicGetterKindFirst,
            kIntrinsicGetterKindLast),
    "an intrinsic getter receiver kind is outside the pre-checked range");

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_INTRINSICGETTERS_H
