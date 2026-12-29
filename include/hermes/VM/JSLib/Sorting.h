/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_JSLIB_SORTING_H
#define HERMES_VM_JSLIB_SORTING_H

#include <cstdint>

#include "hermes/VM/ArrayStorage.h"
#include "hermes/VM/CallResult.h"
#include "hermes/VM/Handle.h"

namespace hermes {
namespace vm {

class Callable;
class Runtime;

/// Stable Timsort over arr[0..count).
///
/// \pre \p arr is private storage to which user JS has no reference.
/// \pre count <= arr->size().
/// \pre No element in arr[0..count) is empty (a hole) or undefined.
/// \param compareFn Optional JS comparator (null handle for default ToString
///   lexicographic sort).
/// \return ExecutionStatus::EXCEPTION immediately if compareFn, ToNumber,
///   ToString, or scratch allocation throws. On exception, arr[0..count) may
///   be partially reordered; callers must not expose it to JS.
ExecutionStatus timSort(
    Runtime &runtime,
    Handle<ArrayStorageSmall> arr,
    uint32_t count,
    Handle<Callable> compareFn);

} // namespace vm
} // namespace hermes

#endif
