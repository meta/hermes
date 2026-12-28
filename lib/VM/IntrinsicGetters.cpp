/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#define DEBUG_TYPE "vm"
#include "hermes/VM/IntrinsicGetters.h"

#include "hermes/Support/Statistic.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/HiddenClass.h"
#include "hermes/VM/JSArrayBuffer.h"
#include "hermes/VM/JSDataView.h"
#include "hermes/VM/JSMapImpl.h"
#include "hermes/VM/JSNativeFunctions.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/JSTypedArray.h"
#include "hermes/VM/PropertyAccessor.h"
#include "hermes/VM/Runtime.h"

HERMES_SLOW_STATISTIC(
    NumGetByIdIntrinsic,
    "NumGetByIdIntrinsic: Number of property 'read by id' intrinsic getter "
    "reads served without the call");

namespace hermes {
namespace vm {

namespace {

/// \return the symbol of the predefined string \p s.
SymbolID sym(Predefined::Str s) {
  return Predefined::getSymbolID(s);
}

/// \return true if \p holder has an own accessor property \p name whose
/// getter is a NativeFunction with function pointer \p fn. Comparing the
/// function pointer needs no rooted original getter, and rejects one
/// intrinsic getter installed under another's name. Allocates nothing.
bool hasIntrinsicGetter(
    Runtime &runtime,
    JSObject *holder,
    SymbolID name,
    NativeFunctionPtr fn) {
  NamedPropertyDescriptor desc;
  if (!HiddenClass::findOwnPropertyNoAlloc(
          holder->getClass(runtime), runtime, name, desc))
    return false;
  if (!desc.flags.accessor || desc.flags.hostObject || desc.flags.proxyObject)
    return false;
  auto *accessor = vmcast<PropertyAccessor>(
      JSObject::getNamedSlotValueUnsafe(holder, runtime, desc)
          .getObject(runtime));
  auto *getter =
      dyn_vmcast_or_null<NativeFunction>(accessor->getter.get(runtime));
  return getter && getter->getFunctionPtr() == fn;
}

/// \return true if \p proto has none of the names `length`, `byteLength`
/// and `byteOffset` as own properties, and \p base as its parent: reads
/// through \p proto reach the getters on \p base. Allocates nothing.
bool isUnshadowedTypedArrayProto(
    Runtime &runtime,
    JSObject *proto,
    JSObject *base) {
  if (proto->getParent(runtime) != base)
    return false;
  HiddenClass *clazz = proto->getClass(runtime);
  NamedPropertyDescriptor desc;
  for (Predefined::Str s :
       {Predefined::length, Predefined::byteLength, Predefined::byteOffset}) {
    if (HiddenClass::findOwnPropertyNoAlloc(clazz, runtime, sym(s), desc))
      return false;
  }
  return true;
}

/// \return whether group \p g holds now (see intrinsicGetterGroupValid).
/// Allocates nothing.
bool checkGroup(Runtime &runtime, IntrinsicGetterGroup g) {
  NoAllocScope noAlloc(runtime);
  switch (g) {
    case IntrinsicGetterGroup::TypedArray: {
      JSObject *base = *runtime.typedArrayBasePrototype;
      if (!hasIntrinsicGetter(
              runtime,
              base,
              sym(Predefined::length),
              typedArrayPrototypeLength) ||
          !hasIntrinsicGetter(
              runtime,
              base,
              sym(Predefined::byteLength),
              typedArrayPrototypeByteLength) ||
          !hasIntrinsicGetter(
              runtime,
              base,
              sym(Predefined::byteOffset),
              typedArrayPrototypeByteOffset))
        return false;
#define TYPED_ARRAY(name, type)                          \
  if (!isUnshadowedTypedArrayProto(                      \
          runtime, *runtime.name##ArrayPrototype, base)) \
    return false;
#include "hermes/VM/TypedArrays.def"
      return true;
    }
    case IntrinsicGetterGroup::ArrayBuffer:
      return hasIntrinsicGetter(
          runtime,
          *runtime.arrayBufferPrototype,
          sym(Predefined::byteLength),
          arrayBufferPrototypeByteLength);
    case IntrinsicGetterGroup::DataView:
      return hasIntrinsicGetter(
                 runtime,
                 *runtime.dataViewPrototype,
                 sym(Predefined::byteLength),
                 dataViewPrototypeByteLength) &&
          hasIntrinsicGetter(
                 runtime,
                 *runtime.dataViewPrototype,
                 sym(Predefined::byteOffset),
                 dataViewPrototypeByteOffset);
    case IntrinsicGetterGroup::Map:
      return hasIntrinsicGetter(
          runtime,
          *runtime.mapPrototype,
          sym(Predefined::size),
          mapPrototypeSizeGetter);
    case IntrinsicGetterGroup::Set:
      return hasIntrinsicGetter(
          runtime,
          *runtime.setPrototype,
          sym(Predefined::size),
          setPrototypeSizeGetter);
    case IntrinsicGetterGroup::_count:
      break;
  }
  llvm_unreachable("invalid IntrinsicGetterGroup");
}

/// Revalidate group \p g at the full parent cache epoch \p epoch and
/// record the result. \return whether \p g is valid. Allocates nothing.
LLVM_ATTRIBUTE_NOINLINE bool
revalidate(Runtime &runtime, IntrinsicGetterGroup g, uint64_t epoch) {
  ++runtime.intrinsicGetterRevalidations_;
  bool valid = checkGroup(runtime, g);
  runtime.intrinsicGetterCheckedEpoch_[(size_t)g] = epoch;
  runtime.intrinsicGetterValidEpoch_[(size_t)g] = valid ? epoch : 0;
  return valid;
}

} // namespace

bool intrinsicGetterGroupValid(Runtime &runtime, IntrinsicGetterGroup g) {
  assert(g < IntrinsicGetterGroup::_count && "invalid IntrinsicGetterGroup");
  uint64_t epoch = runtime.getFullParentCacheEpoch();
  // Valid at this epoch: nothing marked has changed since the check.
  if (LLVM_LIKELY(runtime.intrinsicGetterValidEpoch_[(size_t)g] == epoch))
    return true;
  // Already found invalid at this epoch: only an epoch bump can change it.
  if (runtime.intrinsicGetterCheckedEpoch_[(size_t)g] == epoch)
    return false;
  return revalidate(runtime, g, epoch);
}

OptValue<HermesValue> tryGetIntrinsicGetterSlow(
    Runtime &runtime,
    JSObject *obj,
    SymbolID name,
    IntrinsicGetterHit *hit) {
  NoAllocScope noAlloc(runtime);
  CellKind kind = obj->getKind();
  IntrinsicGetterGroup group;
  double value;

  if (kindInRange(
          kind,
          CellKind::TypedArrayBaseKind_first,
          CellKind::TypedArrayBaseKind_last)) {
    // Each kind's instances share one root class whose parent is that
    // kind's prototype.
    HiddenClass *rootClass;
    switch (kind) {
#define TYPED_ARRAY(name, type)              \
  case CellKind::name##ArrayKind:            \
    rootClass = *runtime.class##name##Array; \
    break;
#include "hermes/VM/TypedArrays.def"
      default:
        llvm_unreachable("typed array kind missing from TypedArrays.def");
    }
    if (obj->getClass(runtime) != rootClass)
      return llvh::None;
    bool isLength = name == sym(Predefined::length);
    bool isByteLength = name == sym(Predefined::byteLength);
    bool isByteOffset = name == sym(Predefined::byteOffset);
    if (!isLength && !isByteLength && !isByteOffset)
      return llvh::None;
    group = IntrinsicGetterGroup::TypedArray;
    if (!intrinsicGetterGroupValid(runtime, group))
      return llvh::None;
    // The values typedArrayPrototypeLength, typedArrayPrototypeByteLength
    // and typedArrayPrototypeByteOffset return. None of them throws for a
    // typed array.
    auto *ta = vmcast<JSTypedArrayBase>(obj);
    if (!ta->attached(runtime))
      value = 0;
    else if (isLength)
      value = ta->getLength();
    else if (isByteLength)
      value = ta->getByteLength();
    else
      value = ta->getByteOffset();
  } else if (kind == CellKind::JSArrayBufferKind) {
    if (obj->getClass(runtime) != *runtime.classJSArrayBuffer ||
        name != sym(Predefined::byteLength))
      return llvh::None;
    group = IntrinsicGetterGroup::ArrayBuffer;
    if (!intrinsicGetterGroupValid(runtime, group))
      return llvh::None;
    // arrayBufferPrototypeByteLength: 0 once detached.
    value = vmcast<JSArrayBuffer>(obj)->size();
  } else if (kind == CellKind::JSDataViewKind) {
    if (obj->getClass(runtime) != *runtime.classJSDataView)
      return llvh::None;
    bool isByteLength = name == sym(Predefined::byteLength);
    if (!isByteLength && name != sym(Predefined::byteOffset))
      return llvh::None;
    group = IntrinsicGetterGroup::DataView;
    if (!intrinsicGetterGroupValid(runtime, group))
      return llvh::None;
    // dataViewPrototypeByteLength and dataViewPrototypeByteOffset throw a
    // TypeError on a detached buffer: leave that to the getter.
    auto *dv = vmcast<JSDataView>(obj);
    if (!dv->attached(runtime))
      return llvh::None;
    value = isByteLength ? dv->byteLength() : dv->byteOffset();
  } else if (kind == CellKind::JSMapKind) {
    if (obj->getClass(runtime) != *runtime.classJSMap ||
        name != sym(Predefined::size))
      return llvh::None;
    group = IntrinsicGetterGroup::Map;
    if (!intrinsicGetterGroupValid(runtime, group))
      return llvh::None;
    value = vmcast<JSMap>(obj)->size();
  } else if (kind == CellKind::JSSetKind) {
    if (obj->getClass(runtime) != *runtime.classJSSet ||
        name != sym(Predefined::size))
      return llvh::None;
    group = IntrinsicGetterGroup::Set;
    if (!intrinsicGetterGroupValid(runtime, group))
      return llvh::None;
    value = vmcast<JSSet>(obj)->size();
  } else {
    return llvh::None;
  }

  ++NumGetByIdIntrinsic;
  if (hit)
    *hit = IntrinsicGetterHit{group, kind};
  return HermesValue::encodeTrustedNumberValue(value);
}

} // namespace vm
} // namespace hermes

#undef DEBUG_TYPE
