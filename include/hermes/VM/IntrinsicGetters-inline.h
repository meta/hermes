/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_INTRINSICGETTERS_INLINE_H
#define HERMES_VM_INTRINSICGETTERS_INLINE_H

#include "hermes/VM/IntrinsicGetters.h"
#include "hermes/VM/JSObject.h"

namespace hermes {
namespace vm {

/// Read the property \p name of \p obj without calling its getter, as
/// tryGetIntrinsicGetterSlow describes. A receiver whose cell kind no group
/// serves (most misses: plain objects, arrays, functions) is rejected here
/// on its kind, without the call. Never allocates, is not a GC safepoint and
/// does not throw. (Defined here, not in IntrinsicGetters.h, because
/// Runtime.h includes that header before JSObject is complete.)
/// \return the value the getter would return, and describe the read in
///   \p hit if it is not null; or None.
inline OptValue<HermesValue> tryGetIntrinsicGetter(
    Runtime &runtime,
    JSObject *obj,
    SymbolID name,
    IntrinsicGetterHit *hit = nullptr) {
  if (LLVM_LIKELY(!kindInRange(
          obj->getKind(), kIntrinsicGetterKindFirst, kIntrinsicGetterKindLast)))
    return llvh::None;
  return tryGetIntrinsicGetterSlow(runtime, obj, name, hit);
}

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_INTRINSICGETTERS_INLINE_H
