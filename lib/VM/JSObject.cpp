/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/JSObject.h"

#include "SHUnitExt.h"
#include "hermes/VM/BuildMetadata.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/ComputedPropertyCache-inline.h"
#include "hermes/VM/DecoratedObject.h"
#include "hermes/VM/Domain.h"
#include "hermes/VM/FastArray.h"
#include "hermes/VM/HostModel.h"
#include "hermes/VM/InternalProperty.h"
#include "hermes/VM/JSArray.h"
#include "hermes/VM/JSCallSite.h"
#include "hermes/VM/JSCallableProxy.h"
#include "hermes/VM/JSDataView.h"
#include "hermes/VM/JSDate.h"
#include "hermes/VM/JSError.h"
#include "hermes/VM/JSFinalizationRegistry.h"
#include "hermes/VM/JSGeneratorObject.h"
#include "hermes/VM/JSLib.h"
#include "hermes/VM/JSLib/JSLibStorage.h"
#include "hermes/VM/JSMapImpl.h"
#include "hermes/VM/JSObject-inline.h"
#include "hermes/VM/JSProxy.h"
#include "hermes/VM/JSRegExp.h"
#include "hermes/VM/JSRegExpStringIterator.h"
#include "hermes/VM/JSTypedArray.h"
#include "hermes/VM/JSWeakMapImpl.h"
#include "hermes/VM/JSWeakRef.h"
#include "hermes/VM/NativeState.h"
#include "hermes/VM/Operations.h"
#include "hermes/VM/PrimitiveBox.h"
#include "hermes/VM/PropertyAccessor.h"
#include "hermes/VM/SingleObject.h"
#include "hermes/VM/StaticHUtils.h"

#include "llvh/ADT/DenseSet.h"
#include "llvh/ADT/ScopeExit.h"

namespace hermes {
namespace vm {

const ObjectVTable JSObject::vt{
    VTable(
        CellKind::JSObjectKind,
        cellSize<JSObject>(),
        /* allowLargeAlloc */ false,
        nullptr,
        nullptr,
        nullptr
#ifdef HERMES_MEMORY_INSTRUMENTATION
        ,
        VTable::HeapSnapshotMetadata{
            HeapSnapshot::NodeType::Object,
            JSObject::_snapshotNameImpl,
            JSObject::_snapshotAddEdgesImpl,
            nullptr,
            JSObject::_snapshotAddLocationsImpl}
#endif
        ),
    JSObject::_getOwnIndexedRangeImpl,
    JSObject::_haveOwnIndexedImpl,
    JSObject::_getOwnIndexedPropertyFlagsImpl,
    JSObject::_getOwnIndexedImpl,
    JSObject::_setOwnIndexedImpl,
    JSObject::_deleteOwnIndexedImpl,
    JSObject::_checkAllOwnIndexedImpl,
};

void JSObjectBuildMeta(const GCCell *cell, Metadata::Builder &mb) {
  // This call is just for debugging and consistency purposes.
  mb.addJSObjectOverlapSlots(JSObject::numOverlapSlots<JSObject>());

  const auto *self = static_cast<const JSObject *>(cell);
  mb.setVTable(&JSObject::vt);
  mb.setJitCall(&JSObject::_jitCallImpl);
  mb.addField("class", &self->clazzDoNotAccessDirectly_);
  mb.addField("propStorage", &self->propStorage_);

  // Declare the direct properties.
  static const char *directPropName[JSObject::DIRECT_PROPERTY_SLOTS] = {
      "directProp0",
      "directProp1",
      "directProp2",
      "directProp3",
      "directProp4"};
  for (unsigned i = mb.getJSObjectOverlapSlots();
       i < JSObject::DIRECT_PROPERTY_SLOTS;
       ++i) {
    mb.addField(directPropName[i], self->directProps() + i);
  }
}

size_t JSObject::numOverlapSlotsForCellKind(CellKind k) {
  switch (k) {
#define CELL_JSOBJECT_NAME(name, vmClassName) \
  case CellKind::name##Kind:                  \
    return JSObject::numOverlapSlots<vmClassName>();
#include "hermes/VM/CellKinds.def"
    default:
      hermes_fatal("CellKind does not have a known JS class");
  }
}

void JSObject::setEmptyClassUnsafe(
    JSObject *self,
    Runtime &runtime,
    HiddenClass *clazz) {
  assert(
      self->getClass(runtime)->getNumProperties() == 0 &&
      "object must have no properties");
  assert(clazz->getNumProperties() == 0 && "class must be empty");
  assert(
      clazz->getObjectParent(runtime) == self->getParent(runtime) &&
      "parent must not change");
  self->updateClass(runtime, clazz);
}

PseudoHandle<JSObject> JSObject::create(
    Runtime &runtime,
    Handle<JSObject> parentHandle) {
  return create(
      runtime,
      parentHandle,
      runtime.getHiddenClassForPrototype(*parentHandle, runtime.classJSObject));
}

PseudoHandle<JSObject> JSObject::create(
    Runtime &runtime,
    Handle<JSObject> parentHandle,
    Handle<HiddenClass> clazz,
    unsigned propertyCount) {
  unsigned numIndirectSlots = propertyCount <= DIRECT_PROPERTY_SLOTS
      ? 0
      : propertyCount - DIRECT_PROPERTY_SLOTS;
  auto propStorageSize =
      heapAlignSize(PropStorage::allocationSize(numIndirectSlots));

  PseudoHandle<JSObject> result;
  if (numIndirectSlots == 0) {
    // No indirect storage needed, so just create with no slots.
    auto *cell = runtime.makeAFixed<JSObject>(
        runtime, parentHandle, clazz, GCPointerBase::NoBarriers());
    result = JSObjectInit::initToPseudoHandle(runtime, cell);
  } else if (LLVM_UNLIKELY(propertyCount > maxYoungGenAllocationPropCount())) {
    // The object and property storage together are too big to fit in the young
    // gen together, so allocate them separately.
    auto *cell = runtime.makeAFixed<JSObject>(
        runtime, parentHandle, clazz, GCPointerBase::NoBarriers());
    PseudoHandle<JSObject> self =
        JSObjectInit::initToPseudoHandle(runtime, cell);
    result = runtime.ignoreAllocationFailure(
        JSObject::allocatePropStorage(std::move(self), runtime, propertyCount));
  } else {
    static_assert(
        heapAlignSize(
            PropStorage::allocationSize(
                maxYoungGenAllocationPropCount() - DIRECT_PROPERTY_SLOTS) +
                heapAlignSize(cellSize<JSObject>()) <=
            GC::maxYoungGenAllocationSize()),
        "maxYoungGenAllocationPropCount too large");

    // Otherwise, allocate both parts together.
    // This ensures both the object and the property storage are in the young
    // gen.

    auto [obj, storage] = runtime.make2YoungGenUnsafe<JSObject, PropStorage>(
        cellSize<JSObject>(),
        std::tuple<
            Runtime &,
            Handle<JSObject>,
            Handle<HiddenClass>,
            GCPointerBase::NoBarriers>(
            runtime, parentHandle, clazz, GCPointerBase::NoBarriers()),
        propStorageSize,
        std::tuple{});

    NoAllocScope noAlloc{runtime};

    PropStorage::resizeWithinCapacity(storage, runtime, numIndirectSlots);
    obj->propStorage_.set(runtime, storage, runtime.getHeap());

    result = JSObjectInit::initToPseudoHandle(runtime, obj);
  }

  return result;
}

void JSObject::initializeLazyObject(
    Runtime &runtime,
    Handle<JSObject> lazyObject) {
  assert(lazyObject->isLazy(runtime) && "object must be lazy");
  assert(
      lazyObject->getClass(runtime)->isExtensible() &&
      !lazyObject->getClass(runtime)->getIsCachedUsingEpoch() &&
      "lazy objects must be initialized before changing per-object flags");

  Callable::defineLazyProperties(lazyObject, runtime);
  assert(!lazyObject->isLazy(runtime) && "object must no longer be lazy");
}

ObjectID JSObject::getObjectID(JSObject *self, Runtime &runtime) {
  if (LLVM_LIKELY(self->flags_.objectID))
    return self->flags_.objectID;

  // Object ID does not yet exist, get next global ID.
  // Use JenkinsHash to avoid IDs being completely sequential.
  self->flags_.objectID = hermes::jenkinsHashUint32(++runtime.objectIDCounter);
  // Make sure it is not zero.
  if (LLVM_UNLIKELY(!self->flags_.objectID))
    --self->flags_.objectID;
  return self->flags_.objectID;
}

CallResult<PseudoHandle<JSObject>> JSObject::getPrototypeOf(
    PseudoHandle<JSObject> selfHandle,
    Runtime &runtime) {
  if (LLVM_LIKELY(!selfHandle->isProxyObject(runtime))) {
    return createPseudoHandle(selfHandle->getParent(runtime));
  }

  struct : public Locals {
    PinnedValue<JSObject> self;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.self = std::move(selfHandle);
  return JSProxy::getPrototypeOf(lv.self, runtime);
}

/// Raise a ReferenceError (if \p isReference) or a TypeError with the message
/// \p prefix + name of \p name + \p suffix. Kept out of line so that callers
/// need no rooted slot for the temporary string view.
LLVM_ATTRIBUTE_NOINLINE
static ExecutionStatus raiseErrorForSymbolName(
    Runtime &runtime,
    bool isReference,
    const char *prefix,
    SymbolID name,
    const char *suffix) {
  struct : public Locals {
    PinnedValue<StringPrimitive> storage;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto &idTable = runtime.getIdentifierTable();
  if (isReference) {
    return runtime.raiseReferenceError(
        TwineChar16(prefix) + idTable.getStringViewForDev(name, lv.storage) +
        suffix);
  }
  return runtime.raiseTypeError(
      TwineChar16(prefix) + idTable.getStringViewForDev(name, lv.storage) +
      suffix);
}

template <typename F>
void JSObject::replaceClass(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    F &&f) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.clazz = selfHandle->getClass(runtime);
  PseudoHandle<HiddenClass> newClazz = f(lv.clazz);
  selfHandle->updateClass(runtime, newClazz.get());
}

unsigned JSObject::beginBuiltinConstruction(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    unsigned count) {
  // This replaces the class, so it must come first.
  if (LLVM_UNLIKELY(selfHandle->isLazy(runtime)))
    initializeLazyObject(runtime, selfHandle);

  assert(
      !selfHandle->isProxyObject(runtime) &&
      !selfHandle->isHostObject(runtime) &&
      "a proxy or a host object cannot be constructed in a scope");
  assert(
      !selfHandle->getClass(runtime)->isDictionary() &&
      !selfHandle->getClass(runtime)->isTyped() &&
      !selfHandle->getClass(runtime)->isSingleOwner() &&
      "only an object with an ordinary class can be constructed in a scope");

  const unsigned numProperties =
      selfHandle->getClass(runtime)->getNumProperties();
  const unsigned total = numProperties + count;
  assert(
      (!selfHandle->propStorage_ ||
       selfHandle->propStorage_.getNonNull(runtime)->size() == 0 ||
       selfHandle->propStorage_.getNonNull(runtime)->size() +
               DIRECT_PROPERTY_SLOTS <=
           total) &&
      "the existing indirect storage is larger than the total needs");
  replaceClass(
      selfHandle, runtime, [&runtime, total](Handle<HiddenClass> clazz) {
        return HiddenClass::copyToPresizedDictionary(clazz, runtime, total);
      });

  if (total > DIRECT_PROPERTY_SLOTS) {
    // The size must stay what it was: allocateNewSlotStorage extends it
    // within the capacity as the slots are allocated.
    auto storageRes = runtime.ignoreAllocationFailure(
        PropStorage::create(runtime, total - DIRECT_PROPERTY_SLOTS));
    NoAllocScope noAlloc{runtime};
    auto *storage = vmcast<PropStorage>(storageRes);
    if (PropStorage *oldStorage = selfHandle->propStorage_.get(runtime))
      storage->appendWithinCapacity(runtime, oldStorage);
    selfHandle->propStorage_.setNonNull(runtime, storage, runtime.getHeap());
  }

  return numProperties;
}

void JSObject::addBuiltinProperty(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropertyFlags propertyFlags,
    Handle<> valueOrAccessor) {
  assert(
      (!propertyFlags.accessor || vmisa<PropertyAccessor>(*valueOrAccessor)) &&
      "direct add of an accessor that is not a PropertyAccessor");

  // This may allocate, so it must come before anything is read from the object.
  auto shv = SmallHermesValue::encodeHermesValue(*valueOrAccessor, runtime);

  NoAllocScope noAlloc{runtime};
  JSObject *self = *selfHandle;
  HiddenClass *clazz = self->getClass(runtime);
  assert(
      clazz->isDictionary() && clazz->isExtensible() &&
      !clazz->isLazyObject() && !clazz->isProxyObject() &&
      !clazz->isHostObject() &&
      "direct add to an object that is not under construction");
  // Otherwise a collection could take away the room the scope has made.
  assert(
      VTable::getVTable(PropStorage::getCellKind())->trimSize_ == nullptr &&
      "trimming must be disabled");

  SlotIndex slot =
      HiddenClass::addBuiltinProperty(clazz, runtime, name, propertyFlags);

  if (slot < DIRECT_PROPERTY_SLOTS) {
    self->directProps()[slot].set(shv, runtime.getHeap());
  } else {
    // Make the slot index relative to the indirect storage.
    slot -= DIRECT_PROPERTY_SLOTS;
    PropStorage *storage = self->propStorage_.get(runtime);
    if (LLVM_UNLIKELY(!storage || slot >= storage->capacity())) {
      hermes_fatal(
          "BuiltinObjectScope count is too small: slot storage is full");
    }
    if (slot >= storage->size()) {
      assert(slot == storage->size() && "allocated slot must be at end");
      PropStorage::resizeWithinCapacity(storage, runtime, slot + 1);
    }
    storage->set(slot, shv, runtime.getHeap());
  }

  // The class has changed in place: do what updateClass does for a new one.
  if (LLVM_UNLIKELY(clazz->getIsCachedUsingEpoch())) {
    runtime.incParentCacheEpoch();
    if (LLVM_UNLIKELY(clazz->getWatchedByRuntime()))
      runtime.onWatchedObjectChanged();
  }
}

void JSObject::endBuiltinConstruction(
    Handle<JSObject> selfHandle,
    Runtime &runtime) {
  NoAllocScope noAlloc{runtime};
  // Not necessarily the class that beginBuiltinConstruction installed: a
  // delete or an attribute change replaces a dictionary with a new one.
  HiddenClass *clazz = selfHandle->getClass(runtime);
  if (clazz->getNumProperties() <= HiddenClass::kDictionaryThreshold)
    clazz->publishAsSingleOwner();
  else
    clazz->makeDictionaryCacheable();
}

namespace {

CallResult<bool> proxyOpFlags(
    Runtime &runtime,
    PropOpFlags opFlags,
    const char *msg,
    CallResult<bool> res) {
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  if (!*res && opFlags.getThrowOnError()) {
    return runtime.raiseTypeError(msg);
  }
  return res;
}

} // namespace

CallResult<bool> JSObject::setParent(
    JSObject *self,
    Runtime &runtime,
    JSObject *parent,
    PropOpFlags opFlags) {
  if (LLVM_UNLIKELY(self->isProxyObject(runtime))) {
    struct : public Locals {
      PinnedValue<JSObject> self;
      PinnedValue<JSObject> parent;
    } lv;
    LocalsRAII lraii(runtime, &lv);
    lv.self = self;
    lv.parent = parent;
    return proxyOpFlags(
        runtime,
        opFlags,
        "Object is not extensible.",
        JSProxy::setPrototypeOf(lv.self, runtime, lv.parent));
  }
  // ES9 9.1.2
  // 4.
  if (self->getParent(runtime) == parent)
    return true;
  // ES2022 10.4.7 Immutable Prototype Exotic Objects
  // The [[SetPrototypeOf]] for %Object.prototype% is supposed to be
  // SetImmutablePrototype, which returns false when the argument isn't the
  // same as the existing prototype, which we've already checked above.
  // %Object.prototype% is the only object in the spec which is an immutable
  // prototype exotic object.
  // The global object's parent is host-defined,
  // so we also make the global object be an immutable prototype object
  // because modifying the parent of a global object can lead to bizarre
  // states like Proxies in the parent chain of the global object.
  if (LLVM_UNLIKELY(self == runtime.objectPrototypeRawPtr) ||
      LLVM_UNLIKELY(self == runtime.getGlobal().get())) {
    if (opFlags.getThrowOnError()) {
      return runtime.raiseTypeError(
          "Cannot set prototype of immutable prototype object");
    } else {
      return false;
    }
  }
  // 5.
  if (!self->isExtensible(runtime)) {
    if (opFlags.getThrowOnError()) {
      return runtime.raiseTypeError("Object is not extensible.");
    } else {
      return false;
    }
  }
  // 6-8. Check for a prototype cycle.
  for (JSObject *cur = parent; cur; cur = cur->getParent(runtime)) {
    if (cur == self) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError("Prototype cycle detected");
      } else {
        return false;
      }
    } else if (LLVM_UNLIKELY(cur->isProxyObject(runtime))) {
      // TODO this branch should also be used for module namespace and
      // immutable prototype exotic objects.
      break;
    }
  }

  // Changing the parent may result in adding a setter/readonly property in the
  // parent chain that would prevent adding the property to the cached
  // HiddenClass.
  // We must break the cache, so increment the epoch.
  if (LLVM_UNLIKELY(self->isCachedUsingEpoch(runtime))) {
    runtime.incParentCacheEpoch();
  }

  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
    PinnedValue<JSObject> self;
    PinnedValue<JSObject> parent;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.self = self;
  lv.clazz = lv.self->getClass(runtime);
  lv.parent = parent;

  // 9.
  lv.clazz = HiddenClass::updateObjectParent(
      lv.clazz, runtime, createPseudoHandle(*lv.parent));
  lv.self->updateClass(runtime, *lv.clazz);

  // 10.
  return true;
}

ExecutionStatus JSObject::allocateNewSlotStorage(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SlotIndex newSlotIndex,
    Handle<> valueHandle) {
  // If it is a direct property, just store the value and we are done.
  if (LLVM_LIKELY(newSlotIndex < DIRECT_PROPERTY_SLOTS)) {
    auto shv = SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
    selfHandle->directProps()[newSlotIndex].set(shv, runtime.getHeap());
    return ExecutionStatus::RETURNED;
  }

  // Make the slot index relative to the indirect storage.
  newSlotIndex -= DIRECT_PROPERTY_SLOTS;

  // Allocate a new property storage if not already allocated.
  if (LLVM_UNLIKELY(!selfHandle->propStorage_)) {
    // Allocate new storage.
    assert(newSlotIndex == 0 && "allocated slot must be at end");
    auto arrRes = runtime.ignoreAllocationFailure(
        PropStorage::create(runtime, DEFAULT_PROPERTY_CAPACITY));
    selfHandle->propStorage_.setNonNull(
        runtime, vmcast<PropStorage>(arrRes), runtime.getHeap());
  } else if (auto propStoragePtr = selfHandle->propStorage_.getNonNull(runtime);
             LLVM_UNLIKELY(newSlotIndex >= propStoragePtr->capacity())) {
    // Reallocate the existing one.
    assert(
        newSlotIndex == selfHandle->propStorage_.getNonNull(runtime)->size() &&
        "allocated slot must be at end");

    UsePinnedValueRAII<PropStorage> propStorageUse{runtime.hvStorageTmp};
    propStorageUse = propStoragePtr;
    if (LLVM_UNLIKELY(
            PropStorage::resize(propStorageUse, runtime, newSlotIndex + 1) ==
            ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    };
    selfHandle->propStorage_.setNonNull(
        runtime, propStorageUse.get(), runtime.getHeap());
  }

  {
    NoAllocScope scope{runtime};
    auto *const propStorage = selfHandle->propStorage_.getNonNull(runtime);
    if (newSlotIndex >= propStorage->size()) {
      assert(
          newSlotIndex == propStorage->size() &&
          "allocated slot must be at end");
      PropStorage::resizeWithinCapacity(propStorage, runtime, newSlotIndex + 1);
    }
  }
  // This must be done after the call to resizeWithinCapacity, since
  // encodeHermesValue may allocate and cause the ArrayStorage to be trimmed.
  auto shv = SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
  // If we don't need to resize, just store it directly.
  selfHandle->propStorage_.getNonNull(runtime)->set(
      newSlotIndex, shv, runtime.getHeap());
  return ExecutionStatus::RETURNED;
}

CallResult<PseudoHandle<>> JSObject::getNamedPropertyValue_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<JSObject> propObj,
    NamedPropertyDescriptor desc) {
  if (LLVM_LIKELY(!desc.flags.accessor))
    return getNamedSlotValue(propObj, runtime, desc);

  // It's now valid to use the Internal variant because we know it's an
  // accessor.
  auto *accessor = vmcast<PropertyAccessor>(
      getNamedSlotValueUnsafe(propObj.get(), runtime, desc).getObject(runtime));
  if (!accessor->getter)
    return createPseudoHandle(HermesValue::encodeUndefinedValue());

  struct : public Locals {
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.getter = accessor->getter.getNonNull(runtime);
  // Execute the accessor on this object.
  return Callable::executeCall0(lv.getter, runtime, selfHandle);
}

CallResult<PseudoHandle<>> JSObject::getComputedPropertyValueInternal_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<JSObject> propObj,
    ComputedPropertyDescriptor desc) {
  assert(
      !selfHandle->isProxyObject(runtime) && !propObj->isProxyObject(runtime) &&
      "getComputedPropertyValue_RJS cannot be used with proxy objects");

  if (LLVM_LIKELY(!desc.flags.accessor))
    return createPseudoHandle(getComputedSlotValueUnsafe(
        createPseudoHandle(propObj.get()), runtime, desc));

  auto *accessor = vmcast<PropertyAccessor>(getComputedSlotValueUnsafe(
      createPseudoHandle(propObj.get()), runtime, desc));
  if (!accessor->getter)
    return createPseudoHandle(HermesValue::encodeUndefinedValue());

  struct : public Locals {
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.getter = accessor->getter.getNonNull(runtime);
  // Execute the accessor on this object.
  return Callable::executeCall0(lv.getter, runtime, selfHandle);
}

CallResult<PseudoHandle<>> JSObject::getComputedPropertyValue_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<JSObject> propObj,
    ComputedPropertyDescriptor desc,
    Handle<> nameValHandle) {
  if (!propObj) {
    return createPseudoHandle(HermesValue::encodeEmptyValue());
  }

  if (LLVM_LIKELY(!desc.flags.proxyObject)) {
    return JSObject::getComputedPropertyValueInternal_RJS(
        selfHandle, runtime, propObj, desc);
  }

  struct : public Locals {
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  CallResult<PseudoHandle<>> keyRes = toPropertyKey(runtime, nameValHandle);
  if (LLVM_UNLIKELY(keyRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*keyRes);
  CallResult<bool> hasRes = JSProxy::hasComputed(propObj, runtime, lv.key);
  if (LLVM_UNLIKELY(hasRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  if (!*hasRes) {
    return createPseudoHandle(HermesValue::encodeEmptyValue());
  }
  return JSProxy::getComputed(propObj, runtime, lv.key, selfHandle);
}

CallResult<uint32_t> JSObject::appendSparseArrayIndices(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    bool includeNonEnumerable,
    Handle<JSArray> keys) {
  struct : public Locals {
    PinnedValue<> index;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  uint32_t count = 0;
  for (const uint32_t i :
       sparseArrayIndices(*selfHandle, runtime, !includeNonEnumerable)) {
    lv.index = HermesValue::encodeTrustedNumberValue(i);
    if (LLVM_UNLIKELY(
            JSArray::setElementAt(keys, runtime, count++, lv.index) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }
  return count;
}

CallResult<PseudoHandle<JSArray>> JSObject::getOwnPropertyKeys(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    OwnKeysFlags okFlags) {
  assert(
      (okFlags.getIncludeNonSymbols() || okFlags.getIncludeSymbols()) &&
      "Can't exclude symbols and strings");
  struct : public Locals {
    PinnedValue<JSArray> array;
    PinnedValue<JSArray> hostObjectSymbols;
    PinnedValue<> tmp;
    PinnedValue<HiddenClass> clazz;
    PinnedValue<SymbolID> id;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  if (LLVM_UNLIKELY(
          selfHandle->isLazy(runtime) || selfHandle->isProxyObject(runtime))) {
    if (selfHandle->isProxyObject(runtime)) {
      return JSProxy::ownPropertyKeys(selfHandle, runtime, okFlags);
    }
    assert(selfHandle->isLazy(runtime) && "descriptor flags are impossible");
    initializeLazyObject(runtime, selfHandle);
  }

  auto range = getOwnIndexedRange(selfHandle.get(), runtime);

  // The common case: the string keys of an object that has no indexed
  // elements and no index-like property names, and is not a host object.
  // Its keys are the names in its hidden class, in the class's order, with
  // nothing to sort, merge or deduplicate. So the array is created at the
  // size of the class and filled in place.
  if (LLVM_LIKELY(
          range.first == range.second && okFlags.getIncludeNonSymbols() &&
          !okFlags.getIncludeSymbols() && !selfHandle->isHostObject(runtime) &&
          !selfHandle->getClass(runtime)->getHasIndexLikeProperties())) {
    const uint32_t numProps = selfHandle->getClass(runtime)->getNumProperties();
    auto arrayRes = JSArray::create(runtime, numProps, numProps);
    if (LLVM_UNLIKELY(arrayRes == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    lv.array = std::move(*arrayRes);
    lv.clazz = selfHandle->getClass(runtime);
    uint32_t index = 0;
    HiddenClass::forEachProperty(
        lv.clazz,
        runtime,
        [&runtime, okFlags, &lv, &index](
            SymbolID id, NamedPropertyDescriptor desc) {
          if (desc.flags.privateName || !isPropertyNamePrimitive(id))
            return;
          if (!okFlags.getIncludeNonEnumerable() && !desc.flags.enumerable)
            return;
          // Materializing the string may allocate, so it comes before the
          // array is dereferenced.
          SmallHermesValue shv = okFlags.getKeepSymbols()
              ? SmallHermesValue::encodeSymbolValue(id)
              : SmallHermesValue::encodeStringValue(
                    runtime.getStringPrimFromSymbolID(id), runtime);
          JSArray::unsafeSetExistingElementAt(*lv.array, runtime, index++, shv);
        });
    // The class also holds the names that were skipped.
    if (LLVM_UNLIKELY(index != numProps)) {
      auto cr = JSArray::setLength(lv.array, runtime, index, PropOpFlags{});
      (void)cr;
      assert(
          cr != ExecutionStatus::EXCEPTION && *cr &&
          "JSArray::setLength() failed");
    }
    return createPseudoHandle(*lv.array);
  }

  // The range of a sparse array with elements is that of all indices, so it
  // does not limit the number of elements.
  const bool isSparse =
      LLVM_UNLIKELY(range.second == std::numeric_limits<uint32_t>::max()) &&
      selfHandle->getClass(runtime)->isSparseIndexed();
  const uint32_t maxElements = LLVM_UNLIKELY(isSparse)
      ? vmcast<ArrayImpl>(*selfHandle)
            ->getSparseStorageUnsafe(runtime)
            ->numElements()
      : range.second - range.first;

  // Estimate the capacity of the output array.  This estimate is only
  // reasonable for the non-symbol case.
  const uint32_t capacity = okFlags.getIncludeNonSymbols()
      ? (selfHandle->getClass(runtime)->getNumProperties() + maxElements)
      : 0;

  auto arrayRes = JSArray::create(runtime, capacity, 0);
  if (LLVM_UNLIKELY(arrayRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.array = std::move(*arrayRes);

  // Optional array of SymbolIDs reported via host object API. Only set if
  // hostObjectSymbolCount is non-zero.
  size_t hostObjectSymbolCount = 0;

  // If current object is a host object we need to deduplicate its properties
  llvh::SmallDenseSet<SymbolID::RawType, 16> dedupSet;

  // Output index.
  uint32_t index = 0;

  // Number of indexed properties.
  uint32_t numIndexed = 0;

  // Regular properties with names that are array indexes are stashed here, if
  // encountered.
  llvh::SmallVector<uint32_t, 8> indexNames{};

  // Get host object property names
  if (LLVM_UNLIKELY(selfHandle->isHostObject(runtime))) {
    assert(
        range.first == range.second && "Host objects cannot own indexed range");
    if (vmcast<HostObject>(selfHandle.get())
            ->getHostPropertyNames(lv.hostObjectSymbols) ==
        ExecutionStatus::EXCEPTION) {
      return ExecutionStatus::EXCEPTION;
    }
    hostObjectSymbolCount = lv.hostObjectSymbols->getEndIndex();
  }

  // Iterate the named properties excluding those which use Symbols.
  if (okFlags.getIncludeNonSymbols()) {
    // Iterate the indexed properties.
    if (LLVM_UNLIKELY(isSparse)) {
      auto indicesRes = appendSparseArrayIndices(
          selfHandle, runtime, okFlags.getIncludeNonEnumerable(), lv.array);
      if (LLVM_UNLIKELY(indicesRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      index = *indicesRes;
    } else {
      for (auto i = range.first; i != range.second; ++i) {
        auto res = getOwnIndexedPropertyFlags(selfHandle.get(), runtime, i);
        if (!res)
          continue;

        // If specified, check whether it is enumerable.
        if (!okFlags.getIncludeNonEnumerable() && !res->enumerable)
          continue;

        lv.tmp = HermesValue::encodeTrustedNumberValue(i);
        if (LLVM_UNLIKELY(
                JSArray::setElementAt(lv.array, runtime, index++, lv.tmp) ==
                ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
      }
    }

    numIndexed = index;

    lv.clazz = selfHandle->getClass(runtime);
    bool result = HiddenClass::forEachPropertyWhile(
        lv.clazz,
        runtime,
        [okFlags, &lv, hostObjectSymbolCount, &index, &indexNames, &dedupSet](
            Runtime &runtime, SymbolID id, NamedPropertyDescriptor desc) {
          if (desc.flags.privateName)
            return true;
          if (!isPropertyNamePrimitive(id)) {
            return true;
          }

          // If specified, check whether it is enumerable.
          if (!okFlags.getIncludeNonEnumerable()) {
            if (!desc.flags.enumerable)
              return true;
          }

          // Host properties might overlap with the ones recognized by the
          // hidden class. If we're dealing with a host object then keep track
          // of hidden class properties for the deduplication purposes.
          if (LLVM_UNLIKELY(hostObjectSymbolCount > 0)) {
            dedupSet.insert(id.unsafeGetRaw());
          }

          // Check if this property is an integer index. If it is, we stash it
          // away to deal with it later. This check should be fast since most
          // property names don't start with a digit.
          auto propNameAsIndex =
              runtime.getIdentifierTable().symbolToArrayIndex(id);
          if (LLVM_UNLIKELY(propNameAsIndex)) {
            indexNames.push_back(*propNameAsIndex);
            return true;
          }

          if (okFlags.getKeepSymbols()) {
            lv.tmp = HermesValue::encodeSymbolValue(id);
          } else {
            lv.tmp = HermesValue::encodeStringValue(
                runtime.getStringPrimFromSymbolID(id));
          }
          return JSArray::setElementAt(lv.array, runtime, index++, lv.tmp) !=
              ExecutionStatus::EXCEPTION;
        });

    if (LLVM_UNLIKELY(!result))
      return ExecutionStatus::EXCEPTION;
  }

  // Now iterate the named properties again, including only Symbols.
  if (okFlags.getIncludeSymbols()) {
    lv.clazz = selfHandle->getClass(runtime);
    bool result = HiddenClass::forEachPropertyWhile(
        lv.clazz,
        runtime,
        [okFlags, &lv, &index, hostObjectSymbolCount, &dedupSet](
            Runtime &runtime, SymbolID id, NamedPropertyDescriptor desc) {
          if (desc.flags.privateName)
            return true;
          if (!isSymbolPrimitive(id)) {
            return true;
          }
          // If specified, check whether it is enumerable.
          if (!okFlags.getIncludeNonEnumerable()) {
            if (!desc.flags.enumerable)
              return true;
          }

          // Keep track of hidden class properties for deduplication purposes.
          if (LLVM_UNLIKELY(hostObjectSymbolCount > 0)) {
            dedupSet.insert(id.unsafeGetRaw());
          }

          lv.id = id;
          return JSArray::setElementAt(lv.array, runtime, index++, lv.id) !=
              ExecutionStatus::EXCEPTION;
        });
    if (LLVM_UNLIKELY(!result))
      return ExecutionStatus::EXCEPTION;
  }

  // Iterate over HostObject properties and append them to the array. Do not
  // append duplicates.
  if (LLVM_UNLIKELY(hostObjectSymbolCount != 0)) {
    for (size_t i = 0; i < hostObjectSymbolCount; ++i) {
      assert(
          lv.hostObjectSymbols->at(runtime, i).isSymbol() &&
          "Host object needs to return array of SymbolIDs");
      SymbolID id = lv.hostObjectSymbols->at(runtime, i).getSymbol();
      assert(
          !InternalProperty::isInternal(id) &&
          "host object returned reserved symbol");

      auto success = dedupSet.insert(id.unsafeGetRaw()).second;
      // Skip if it duplicates a hidden class property.
      if (!success) {
        continue;
      }

      if (id.isNotUniqued()) {
        // If not including symbols, symbol id should be uniqued.
        if (!okFlags.getIncludeSymbols()) {
          continue;
        }

        // Return the original symbol value.
        lv.tmp = HermesValue::encodeSymbolValue(id);
      } else {
        // If not including strings, symbol id should not be uniqued.
        if (!okFlags.getIncludeNonSymbols()) {
          continue;
        }

        // We should do this only if it's a string property.
        auto propNameAsIndex =
            runtime.getIdentifierTable().symbolToArrayIndex(id);
        if (LLVM_UNLIKELY(propNameAsIndex)) {
          indexNames.push_back(*propNameAsIndex);
          continue;
        }

        // Return string value to caller.
        lv.tmp = HermesValue::encodeStringValue(
            runtime.getStringPrimFromSymbolID(id));
      }
      if (LLVM_UNLIKELY(
              JSArray::setElementAt(lv.array, runtime, index++, lv.tmp) ==
              ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
    }
  }

  // The end (exclusive) of the named properties.
  uint32_t endNamed = index;

  // Properly set the length of the array.
  auto cr = JSArray::setLength(
      lv.array, runtime, endNamed + indexNames.size(), PropOpFlags{});
  (void)cr;
  assert(
      cr != ExecutionStatus::EXCEPTION && *cr && "JSArray::setLength() failed");

  // If we have no index-like names, we are done.
  if (LLVM_LIKELY(indexNames.empty()))
    return createPseudoHandle(*lv.array);

  // In the unlikely event that we encountered index-like names, we need to sort
  // them and merge them with the real indexed properties. Note that it is
  // guaranteed that there are no clashes.
  std::sort(indexNames.begin(), indexNames.end());

  // Also make space for the new elements by shifting all the named properties
  // to the right. First, resize the array.
  JSArray::setStorageEndIndex(lv.array, runtime, endNamed + indexNames.size());

  // Shift the non-index property names. The region [numIndexed..endNamed) is
  // moved to [numIndexed+indexNames.size()..array->size()).
  // TODO: optimize this by implementing memcpy-like functionality in ArrayImpl.
  for (uint32_t last = endNamed, toLast = lv.array->getEndIndex();
       last != numIndexed;) {
    --last;
    --toLast;
    lv.tmp = lv.array->at(runtime, last).unboxToHV(runtime);
    if (LLVM_UNLIKELY(
            JSArray::setElementAt(lv.array, runtime, toLast, lv.tmp) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }

  // Now we need to merge the indexes in indexNames and the array
  // [0..numIndexed). We start from the end and copy the larger element from
  // either array.
  // 1+ the destination position to copy into.
  for (uint32_t toLast = numIndexed + indexNames.size(),
                indexNamesLast = indexNames.size();
       toLast != 0;) {
    if (numIndexed) {
      uint32_t a =
          (uint32_t)lv.array->at(runtime, numIndexed - 1).getNumber(runtime);
      uint32_t b;

      if (indexNamesLast && (b = indexNames[indexNamesLast - 1]) > a) {
        lv.tmp = HermesValue::encodeTrustedNumberValue(b);
        --indexNamesLast;
      } else {
        lv.tmp = HermesValue::encodeTrustedNumberValue(a);
        --numIndexed;
      }
    } else {
      assert(indexNamesLast && "prematurely ran out of source values");
      lv.tmp =
          HermesValue::encodeTrustedNumberValue(indexNames[indexNamesLast - 1]);
      --indexNamesLast;
    }

    --toLast;
    if (LLVM_UNLIKELY(
            JSArray::setElementAt(lv.array, runtime, toLast, lv.tmp) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }

  return createPseudoHandle(*lv.array);
}

/// Convert a value to string unless already converted
/// \param nameValHandle [Handle<>] the value to convert
/// \param str [MutableHandle<StringPrimitive>] the string is stored
///   there. Must be initialized to null initially.
#define LAZY_TO_STRING(runtime, nameValHandle, str)       \
  do {                                                    \
    if (!str) {                                           \
      auto status = toString_RJS(runtime, nameValHandle); \
      assert(                                             \
          status != ExecutionStatus::EXCEPTION &&         \
          "toString() of primitive cannot fail");         \
      str = status->get();                                \
    }                                                     \
  } while (0)

/// Convert a value to an identifier unless already converted
/// \param nameValHandle [Handle<>] the value to convert
/// \param id [MutableHandle<SymbolID>] the identifier is stored there. Must be
///   a rooted slot (e.g. a PinnedValue<SymbolID> in the caller's Locals),
///   initially INVALID_IDENTIFIER_ID.
#define LAZY_TO_IDENTIFIER(runtime, nameValHandle, id)       \
  do {                                                       \
    if ((*id).isInvalid()) {                                 \
      if (LLVM_UNLIKELY(                                     \
              valueToSymbolID(runtime, nameValHandle, id) == \
              ExecutionStatus::EXCEPTION)) {                 \
        return ExecutionStatus::EXCEPTION;                   \
      }                                                      \
    }                                                        \
  } while (0)

/// Convert a value to array index, if possible.
/// \param nameValHandle [Handle<>] the value to convert
/// \param str [StringPrimitive *] the string is stored
///   there. Must be initialized to null initially.
/// \param arrayIndex [OptValue<uint32_t>] the array index is stored
///   there.
#define TO_ARRAY_INDEX(runtime, nameValHandle, str, arrayIndex) \
  do {                                                          \
    assert(str == nullptr && "must be null");                   \
    arrayIndex = toArrayIndexFastPath(*nameValHandle);          \
    if (!arrayIndex && !nameValHandle->isSymbol()) {            \
      LAZY_TO_STRING(runtime, nameValHandle, str);              \
      arrayIndex = toArrayIndex(str);                           \
    }                                                           \
  } while (0)

/// \return true if the flags of a new property make it suitable for indexed
///   storage. All new indexed properties are enumerable, writable and
///   configurable and have no accessors.
static bool canNewPropertyBeIndexed(DefinePropertyFlags dpf) {
  return dpf.setEnumerable && dpf.enumerable && dpf.setWritable &&
      dpf.writable && dpf.setConfigurable && dpf.configurable &&
      !dpf.setSetter && !dpf.setGetter;
}

/// \return the attributes that \p dpFlags gives a value for: enumerable,
/// writable and configurable are set if they are given.
static inline PropertyFlags givenAttributes(DefinePropertyFlags dpFlags) {
  PropertyFlags given{};
  given.enumerable = dpFlags.setEnumerable;
  given.writable = dpFlags.setWritable;
  given.configurable = dpFlags.setConfigurable;
  return given;
}

/// \return the values of the attributes that \p dpFlags gives. The attributes
/// it does not give are clear.
static inline PropertyFlags givenAttributeValues(DefinePropertyFlags dpFlags) {
  PropertyFlags values{};
  values.enumerable = dpFlags.enumerable;
  values.writable = dpFlags.writable;
  values.configurable = dpFlags.configurable;
  values._flags &= givenAttributes(dpFlags)._flags;
  return values;
}

/// \return the attributes of a new element that \p dpFlags defines. One that is
/// not given is false.
static inline PropertyFlags newElementFlags(DefinePropertyFlags dpFlags) {
  PropertyFlags flags = givenAttributeValues(dpFlags);
  flags.accessor = dpFlags.isAccessor();
  return flags;
}

struct JSObject::Helper {
 public:
  LLVM_ATTRIBUTE_ALWAYS_INLINE
  static SHObjectFlags &flags(JSObject *self) {
    return self->flags_;
  }

  LLVM_ATTRIBUTE_ALWAYS_INLINE
  static OptValue<PropertyFlags>
  getOwnIndexedPropertyFlags(JSObject *self, Runtime &runtime, uint32_t index) {
    return JSObject::getOwnIndexedPropertyFlags(self, runtime, index);
  }

  LLVM_ATTRIBUTE_ALWAYS_INLINE
  static NamedPropertyDescriptor &castToNamedPropertyDescriptorRef(
      ComputedPropertyDescriptor &desc) {
    return desc.castToNamedPropertyDescriptorRef();
  }

  static JSObject *searchFromSpecial(
      Handle<JSObject> selfHandle,
      Runtime &runtime,
      SymbolID name,
      NamedPropertyDescriptor &desc,
      bool isReceiver);
};

namespace {

/// The fast paths of getOwnComputedPrimitiveDescriptor for a key that is an
/// obvious array index. They need no SymbolID, so they run before any Locals.
/// \return the result if they decide it, or None.
LLVM_ATTRIBUTE_ALWAYS_INLINE
inline OptValue<bool> getOwnComputedPrimitiveDescriptorFastIndex(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    ComputedPropertyDescriptor &desc) {
  auto arrayIndex = toArrayIndexFastPath(*nameValHandle);
  if (!arrayIndex)
    return llvh::None;

  if (selfHandle->indexedStorageIsAuthoritative(runtime)) {
    auto res = JSObject::Helper::getOwnIndexedPropertyFlags(
        selfHandle.get(), runtime, *arrayIndex);
    if (res) {
      // This a valid array index, residing in our indexed storage.
      desc.flags = *res;
      desc.flags.indexed = 1;
      desc.slot = *arrayIndex;
      return true;
    }

    // This a valid array index, but we don't have it in our indexed storage,
    // and we don't have index-like named properties.
    return false;
  }

  if (!selfHandle->getClass(runtime)->getHasIndexLikeProperties() &&
      !selfHandle->isHostObject(runtime) && !selfHandle->isLazy(runtime) &&
      !selfHandle->isProxyObject(runtime)) {
    // Early return to handle the case where an object definitely has no
    // index-like properties. This avoids allocating a new StringPrimitive and
    // uniquing it below.
    return false;
  }
  return llvh::None;
}

/// ES5.1 8.12.1.

/// A helper which takes a SymbolID which caches the conversion of
/// nameValHandle if it's needed.  It should be default constructed,
/// and may or may not be set.  This has been measured to be a useful
/// perf win.  Note that always_inline seems to be ignored on static
/// methods, so this function has to be local to the cpp file in order
/// to be inlined for the perf win.
///
/// \p tmpSymbolStorageUnused is not actually used. We pass it around to
/// ensure that it is still alive from the call that needed it.
LLVM_ATTRIBUTE_ALWAYS_INLINE
inline CallResult<bool> getOwnComputedPrimitiveDescriptorImpl(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    JSObject::IgnoreProxy ignoreProxy,
    MutableHandle<SymbolID> id,
    ComputedPropertyDescriptor &desc) {
  assert(
      !nameValHandle->isObject() &&
      "nameValHandle passed to "
      "getOwnComputedPrimitiveDescriptor "
      "cannot be an object");

  // Try the fast paths first if we have "fast" index properties and the
  // property name is an obvious index.
  if (auto fast = getOwnComputedPrimitiveDescriptorFastIndex(
          selfHandle, runtime, nameValHandle, desc))
    return *fast;

  // Convert the string to a SymbolID
  LAZY_TO_IDENTIFIER(runtime, nameValHandle, id);

  // Look for a named property with this name.
  if (JSObject::getOwnNamedDescriptor(
          selfHandle,
          runtime,
          *id,
          JSObject::Helper::castToNamedPropertyDescriptorRef(desc))) {
    return true;
  }

  if (LLVM_LIKELY(
          !selfHandle->hasIndexedStorage(runtime) &&
          !selfHandle->isLazy(runtime) &&
          !selfHandle->isProxyObject(runtime))) {
    return false;
  }

  // If we have indexed storage, perform potentially expensive conversions
  // to array index and check it.
  if (selfHandle->hasIndexedStorage(runtime)) {
    // If the name is a valid integer array index, store it here.
    OptValue<uint32_t> arrayIndex;

    // Try to convert the property name to an array index.
    {
      StringPrimitive *strPrim = nullptr;
      TO_ARRAY_INDEX(runtime, nameValHandle, strPrim, arrayIndex);
    }

    if (arrayIndex) {
      auto res = JSObject::Helper::getOwnIndexedPropertyFlags(
          selfHandle.get(), runtime, *arrayIndex);
      if (res) {
        desc.flags = *res;
        desc.flags.indexed = 1;
        desc.slot = *arrayIndex;
        return true;
      }
    }
    return false;
  }

  if (selfHandle->isLazy(runtime)) {
    JSObject::initializeLazyObject(runtime, selfHandle);
    return JSObject::getOwnComputedPrimitiveDescriptor(
        selfHandle, runtime, nameValHandle, ignoreProxy, desc);
  }

  assert(
      selfHandle->isProxyObject(runtime) && "descriptor flags are impossible");
  if (ignoreProxy == JSObject::IgnoreProxy::Yes) {
    return false;
  }
  return JSProxy::getOwnProperty(
      selfHandle, runtime, nameValHandle, desc, nullptr);
}

/// The out-of-line part of getOwnComputedPrimitiveDescriptor, which roots the
/// SymbolID that the key may be converted to.
LLVM_ATTRIBUTE_NOINLINE
CallResult<bool> getOwnComputedPrimitiveDescriptorSlow(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    JSObject::IgnoreProxy ignoreProxy,
    ComputedPropertyDescriptor &desc) {
  struct : public Locals {
    PinnedValue<SymbolID> id;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  return getOwnComputedPrimitiveDescriptorImpl(
      selfHandle, runtime, nameValHandle, ignoreProxy, lv.id, desc);
}

} // namespace

CallResult<bool> JSObject::getOwnComputedPrimitiveDescriptor(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    JSObject::IgnoreProxy ignoreProxy,
    ComputedPropertyDescriptor &desc) {
  if (auto fast = getOwnComputedPrimitiveDescriptorFastIndex(
          selfHandle, runtime, nameValHandle, desc))
    return *fast;
  return getOwnComputedPrimitiveDescriptorSlow(
      selfHandle, runtime, nameValHandle, ignoreProxy, desc);
}

CallResult<bool> JSObject::getOwnComputedDescriptor(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    ComputedPropertyDescriptor &desc) {
  struct : public Locals {
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);
  return JSObject::getOwnComputedPrimitiveDescriptor(
      selfHandle, runtime, lv.key, IgnoreProxy::No, desc);
}

CallResult<bool> JSObject::getOwnComputedDescriptor(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    ComputedPropertyDescriptor &desc,
    MutableHandle<> valueOrAccessor) {
  struct : public Locals {
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);
  // The proxy is ignored here so we can avoid calling
  // JSProxy::getOwnProperty twice on proxies, since
  // getOwnComputedPrimitiveDescriptor doesn't pass back the
  // valueOrAccessor.
  CallResult<bool> res = JSObject::getOwnComputedPrimitiveDescriptor(
      selfHandle, runtime, lv.key, IgnoreProxy::Yes, desc);
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  if (*res) {
    // This is safe because we passed IgnoreProxy::Yes above,
    // meaning that this will return false in proxy cases.
    valueOrAccessor.set(getComputedSlotValueUnsafe(
        createPseudoHandle(selfHandle.get()), runtime, desc));
    return true;
  }
  if (LLVM_UNLIKELY(selfHandle->isProxyObject(runtime))) {
    return JSProxy::getOwnProperty(
        selfHandle, runtime, lv.key, desc, &valueOrAccessor);
  }
  return false;
}

/// \return true if \p name is a numeric index, that is, a canonical numeric
///   string (ES2026 7.1.21). A typed array handles these names itself: each is
///   an element or absent, whatever its prototypes have.
/// This and other functions after it are out of line, so that what only typed
/// arrays need does not take registers from the searches.
LLVM_ATTRIBUTE_NOINLINE
static bool isNumericIndex(Runtime &runtime, SymbolID name) {
  return !Predefined::isNotNumericString(name) &&
      runtime.getIdentifierTable().symbolIsNumericString(name);
}

/// The part of endsAtTypedArray() for a numeric index \p name.
LLVM_ATTRIBUTE_NOINLINE
static void endAtTypedArray(
    JSObject *typedArray,
    Runtime &runtime,
    SymbolID name,
    NamedPropertyDescriptor &desc) {
  // The callers that search for an element by its name are native code and
  // assignments to a primitive. An element is writable, so an assignment to an
  // object that inherits it adds a property, as if it was not there.
  const OptValue<uint32_t> index =
      runtime.getIdentifierTable().symbolToArrayIndex(name);
  desc.flags.endsAtTypedArray = !index ||
      !JSObject::Helper::getOwnIndexedPropertyFlags(
          typedArray, runtime, *index);
}

/// Check if the search for \p name ends at the typed array \p typedArray, which
/// has no named property with this name. If it does, and \p name is not a valid
/// index of the typed array, set the marker in \p desc.
/// The test of the name is inline, because nearly all names fail it.
/// \return true if the search ends there, because \p name is a numeric index.
LLVM_ATTRIBUTE_ALWAYS_INLINE
static inline bool endsAtTypedArray(
    JSObject *typedArray,
    Runtime &runtime,
    SymbolID name,
    NamedPropertyDescriptor &desc) {
  if (LLVM_LIKELY(
          Predefined::isNotNumericString(name) ||
          !runtime.getIdentifierTable().symbolIsNumericString(name)))
    return false;
  endAtTypedArray(typedArray, runtime, name, desc);
  return true;
}

/// Assign \p value to a numeric index, where the search in \p self ended at a
/// typed array, because the index is not a valid one ([[Set]], ES2026 10.4.5).
/// If the typed array is \p receiver, this converts \p value. It stores
/// nothing.
/// \return true, or an exception from the conversion.
LLVM_ATTRIBUTE_NOINLINE
static CallResult<bool> putInvalidIndex_RJS(
    Handle<JSObject> self,
    Runtime &runtime,
    Handle<> receiver,
    Handle<> value) {
  JSObject *typedArray = *self;
  while (!vmisa<JSTypedArrayBase>(typedArray))
    typedArray = typedArray->getParentNonNull(runtime);
  if (receiver->isObject() && receiver->getObject() == typedArray &&
      LLVM_UNLIKELY(
          JSTypedArrayBase::putInvalidIndex_RJS(
              runtime, Handle<JSTypedArrayBase>::vmcast(receiver), value) ==
          ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  return true;
}

/// Go on with the search of getNamedDescriptorUnsafe() at \p selfHandle, whose
/// class isSpecialInSearch(), to the end of the prototype chain.
/// This is a function of its own, because code for these objects in the search
/// in ordinary objects would take registers there and make it slower, even when
/// it does not run.
/// \param isReceiver true if \p selfHandle is the first object of the search.
///   The caller has searched its named properties already. This means that
///   "normal" own properties win over host-defined properties, but there's no
///   cost imposed on own property lookups. This should do what we need in
///   practice, and we can define host vs js property disambiguation however we
///   want.
LLVM_ATTRIBUTE_NOINLINE
JSObject *JSObject::Helper::searchFromSpecial(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    NamedPropertyDescriptor &desc,
    bool isReceiver) {
  struct : public Locals {
    PinnedValue<JSObject> cur;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.cur = *selfHandle;

  // True if the named properties of lv.cur have been searched.
  bool searched = isReceiver;
  do {
    if (LLVM_LIKELY(!lv.cur->getClass(runtime)->isSpecialInSearch())) {
      if (findProperty(lv.cur, runtime, name, desc))
        return *lv.cur;
    } else if (lv.cur->getClass(runtime)->isTypedArray()) {
      if (!searched && findProperty(lv.cur, runtime, name, desc))
        return *lv.cur;
      if (endsAtTypedArray(*lv.cur, runtime, name, desc))
        return nullptr;
    } else if (lv.cur->isLazy(runtime)) {
      // Initialize the object and perform the lookup again.
      initializeLazyObject(runtime, lv.cur);
      if (findProperty(lv.cur, runtime, name, desc))
        return *lv.cur;
    } else {
      if (lv.cur->isHostObject(runtime)) {
        desc.flags.hostObject = true;
        desc.flags.writable = true;
      } else {
        assert(
            lv.cur->isProxyObject(runtime) &&
            "descriptor flags are impossible");
        desc.flags.proxyObject = true;
      }
      desc.slot = name.unsafeGetRaw();
      return *lv.cur;
    }
    searched = false;
    lv.cur = lv.cur->getParent(runtime);
  } while (*lv.cur);
  return nullptr;
}

JSObject *JSObject::getNamedDescriptorUnsafe(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    NamedPropertyDescriptor &desc) {
  if (findProperty(selfHandle, runtime, name, desc))
    return *selfHandle;

  if (LLVM_UNLIKELY(selfHandle->getClass(runtime)->isSpecialInSearch())) {
    // Handle a Proxy here, because that is short and costs the other objects at
    // most one instruction.
    if (selfHandle->isProxyObject(runtime)) {
      desc.flags.proxyObject = true;
      desc.slot = name.unsafeGetRaw();
      return *selfHandle;
    }
    return Helper::searchFromSpecial(
        selfHandle, runtime, name, desc, /* isReceiver */ true);
  }

  if (selfHandle->getParentGCPtr(runtime)) {
    struct : public Locals {
      PinnedValue<JSObject> head;
    } lv;
    LocalsRAII lraii(runtime, &lv);
    lv.head = selfHandle->getParentNonNull(runtime);
    MutableHandle<JSObject> mutableSelfHandle{lv.head};

    do {
      if (LLVM_UNLIKELY(
              mutableSelfHandle->getClass(runtime)->isSpecialInSearch())) {
        if (mutableSelfHandle->isProxyObject(runtime)) {
          desc.flags.proxyObject = true;
          desc.slot = name.unsafeGetRaw();
          return *mutableSelfHandle;
        }
        return Helper::searchFromSpecial(
            mutableSelfHandle, runtime, name, desc, /* isReceiver */ false);
      }
      if (findProperty(mutableSelfHandle, runtime, name, desc))
        return *mutableSelfHandle;
    } while ((mutableSelfHandle = mutableSelfHandle->getParent(runtime)));
  }

  return nullptr;
}

/// Refuse to add the property \p key, a numeric index that is not valid, to a
/// typed array.
/// \return false, or an exception if \p opFlags ask for one.
LLVM_ATTRIBUTE_NOINLINE
static CallResult<bool>
refuseInvalidIndex(Runtime &runtime, Handle<> key, PropOpFlags opFlags) {
  if (opFlags.getThrowOnError()) {
    return runtime.raiseTypeErrorForValue(
        "Cannot define property ",
        key,
        ", which is not a valid index of the typed array");
  }
  return false;
}

ExecutionStatus JSObject::getComputedPrimitiveDescriptor(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    MutableHandle<JSObject> propObj,
    ComputedPropertyDescWithSymStorage &desc) {
  assert(
      !nameValHandle->isObject() &&
      "nameValHandle passed to "
      "getComputedPrimitiveDescriptor cannot "
      "be an object");

  propObj.castAndSetHermesValue<JSObject>(selfHandle.getHermesValue());

  struct : public Locals {
    PinnedValue<SymbolID> id;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  do {
    // A proxy is ignored here so we can check the bit later and
    // return it back to the caller for additional processing.

    CallResult<bool> res = getOwnComputedPrimitiveDescriptorImpl(
        propObj, runtime, nameValHandle, IgnoreProxy::Yes, lv.id, desc);
    if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    if (*res) {
      return ExecutionStatus::RETURNED;
    }

    // \c lv.id does not outlive this call, so root the converted key in the
    // caller's storage.
    desc._tmpSymbolStorage.set(*lv.id);

    if (LLVM_UNLIKELY(propObj->getClass(runtime)->isSpecialInSearch())) {
      if (propObj->isHostObject(runtime)) {
        desc.flags.hostObject = true;
        desc.flags.writable = true;
        desc.slot = (*lv.id).unsafeGetRaw();
        return ExecutionStatus::RETURNED;
      }
      if (propObj->isProxyObject(runtime)) {
        desc.flags.proxyObject = true;
        desc.slot = (*lv.id).unsafeGetRaw();
        return ExecutionStatus::RETURNED;
      }
      // A typed array does not go on with its prototype for a numeric index. It
      // does not have this one, so it is not valid. If the key has not been
      // converted, it is an array index.
      if (propObj->getClass(runtime)->isTypedArray() &&
          (!(*lv.id).isValid() || isNumericIndex(runtime, *lv.id))) {
        desc.flags.endsAtTypedArray = 1;
        propObj.set(nullptr);
        return ExecutionStatus::RETURNED;
      }
    }
    // This isn't a proxy, so use the faster getParent() instead of
    // getPrototypeOf.
    propObj.set(propObj->getParent(runtime));
  } while (propObj);
  return ExecutionStatus::RETURNED;
}

ExecutionStatus JSObject::getComputedDescriptor(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    MutableHandle<JSObject> propObj,
    ComputedPropertyDescWithSymStorage &desc) {
  struct : public Locals {
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);
  return getComputedPrimitiveDescriptor(
      selfHandle, runtime, lv.key, propObj, desc);
}

CallResult<PseudoHandle<>> JSObject::getNamedWithReceiver_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    Handle<> receiver,
    PropOpFlags opFlags,
    ReadPropertyCacheEntry *cacheEntry) {
  NamedPropertyDescriptor desc;
  // Locate the descriptor. propObj contains the object which may be anywhere
  // along the prototype chain.
  JSObject *propObj = getNamedDescriptorUnsafe(selfHandle, runtime, name, desc);
  if (!propObj) {
    if (LLVM_UNLIKELY(opFlags.getMustExist())) {
      return raiseErrorForSymbolName(
          runtime, true, "Property '", name, "' doesn't exist");
    }
    return createPseudoHandle(HermesValue::encodeUndefinedValue());
  }

  if (LLVM_LIKELY(
          !desc.flags.accessor && !desc.flags.hostObject &&
          !desc.flags.proxyObject)) {
    // The object must not be a proxy or HostObject, given that the descriptor
    // does not indicate them.
    assert(
        !selfHandle->isProxyObject(runtime) &&
        !selfHandle->isHostObject(runtime));
    // The object cannot be lazy after a lookup has occurred.
    assert(!selfHandle->isLazy(runtime));

    // Populate the cache if requested.
    if (cacheEntry && desc.slot <= ReadPropertyCacheEntry::kMaxSlot &&
        !propObj->getClass(runtime)->isDictionaryNoCache()) {
      cacheEntry->clazz = propObj->getClassGCPtr();
      cacheEntry->setSlot(desc.slot);
      if (selfHandle->getParent(runtime) == propObj &&
          !selfHandle->getClass(runtime)->isDictionary()) {
        // Property found on an object in the prototype chain.  The proto
        // cache only works for the immediate proto of the the object,
        // so don't cache for deeper prototypes.  We also don't cache
        // if the object HC is a dictionary; those may gain properties without
        // changing the HC value, which breaks the "negative caching" of
        // the object HC.  Note that own-property caching can use
        // a dictionary HC, as long as it hasn't had any properties deleted (or
        // property flags changed) -- hence the isDictionaryNoCache test above.
        // But for the negative caching we do here, we have to exempt all
        // dictionaries, since adding a property could mean that that a
        // subsequent execution should get the value from the object rather than
        // the prototype.
        cacheEntry->negMatchClazz = selfHandle->getClassGCPtr();
      } else {
        cacheEntry->negMatchClazz = CompressedPointer(nullptr);
      }
    }
    return createPseudoHandle(
        getNamedSlotValueUnsafe(propObj, runtime, desc).unboxToHV(runtime));
  }

  struct : public Locals {
    PinnedValue<Callable> getter;
    PinnedValue<JSObject> proxy;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  if (desc.flags.accessor) {
    auto *accessor = vmcast<PropertyAccessor>(
        getNamedSlotValueUnsafe(propObj, runtime, desc).getPointer(runtime));
    if (!accessor->getter)
      return createPseudoHandle(HermesValue::encodeUndefinedValue());

    // Execute the accessor on this object.
    lv.getter = accessor->getter.getNonNull(runtime);
    return Callable::executeCall0(lv.getter, runtime, receiver);
  } else if (desc.flags.hostObject) {
    auto res = vmcast<HostObject>(propObj)->get(name);
    if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    return createPseudoHandle(*res);
  } else {
    assert(desc.flags.proxyObject && "descriptor flags are impossible");
    lv.proxy = propObj;
    return JSProxy::getNamed(lv.proxy, runtime, name, receiver);
  }
}

CallResult<PseudoHandle<>> JSObject::getNamedOrIndexed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropOpFlags opFlags) {
  if (LLVM_UNLIKELY(selfHandle->hasIndexedStorageOrIsProxy(runtime))) {
    // Note that symbolToArrayIndex can be satisfied without materializing the
    // Identifier.
    if (auto nameAsIndex =
            runtime.getIdentifierTable().symbolToArrayIndex(name)) {
      struct : public Locals {
        PinnedValue<> index;
      } lv;
      LocalsRAII lraii(runtime, &lv);
      lv.index = HermesValue::encodeTrustedNumberValue(*nameAsIndex);
      return getComputed_RJS(selfHandle, runtime, lv.index);
    }
    // The object may have indexed properties, but the symbol is not index-like.
    // Fall through to getNamed().
  }
  return getNamed_RJS(selfHandle, runtime, name, opFlags);
}

/// The part of \c JSObject::getComputedWithReceiver_RJS after its fast paths:
/// search the prototype chain.
/// \param skipSelf true if \p selfHandle is known not to have the property, so
///   that the search starts with its prototype.
LLVM_ATTRIBUTE_ALWAYS_INLINE
inline static CallResult<PseudoHandle<>> getComputedFromChain_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    Handle<> receiver,
    bool skipSelf) {
  // If nameValHandle is an object, we should convert it to string now,
  // because toString may have side-effect, and we want to do this only
  // once.
  struct : public Locals {
    PinnedValue<> key;
    PinnedValue<SymbolID> id;
    PinnedValue<SymbolID> descSym;
    PinnedValue<JSObject> propObj;
    PinnedValue<Callable> getter;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);
  ComputedPropertyDescWithSymStorage desc{lv.descSym};

  // Locate the descriptor. propObj contains the object which may be anywhere
  // along the prototype chain.
  MutableHandle<JSObject> propObj{lv.propObj};
  if (skipSelf) {
    lv.propObj = selfHandle->getParent(runtime);
    if (!*lv.propObj)
      return createPseudoHandle(HermesValue::encodeUndefinedValue());
  }
  if (LLVM_UNLIKELY(
          JSObject::getComputedPrimitiveDescriptor(
              skipSelf ? Handle<JSObject>(lv.propObj) : selfHandle,
              runtime,
              lv.key,
              propObj,
              desc) == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  if (!propObj)
    return createPseudoHandle(HermesValue::encodeUndefinedValue());

  if (LLVM_LIKELY(
          !desc.flags.accessor && !desc.flags.hostObject &&
          !desc.flags.proxyObject)) {
    return createPseudoHandle(
        JSObject::getComputedSlotValueUnsafe(
            createPseudoHandle(propObj.get()), runtime, desc));
  }

  if (desc.flags.accessor) {
    auto *accessor =
        vmcast<PropertyAccessor>(JSObject::getComputedSlotValueUnsafe(
            createPseudoHandle(propObj.get()), runtime, desc));
    if (!accessor->getter)
      return createPseudoHandle(HermesValue::encodeUndefinedValue());

    // Execute the accessor on this object.
    lv.getter = accessor->getter.getNonNull(runtime);
    return Callable::executeCall0(lv.getter, runtime, receiver);
  } else if (desc.flags.hostObject) {
    LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);
    auto propRes = vmcast<HostObject>(propObj.get())->get(*lv.id);
    if (propRes == ExecutionStatus::EXCEPTION)
      return ExecutionStatus::EXCEPTION;
    return createPseudoHandle(*propRes);
  } else {
    assert(desc.flags.proxyObject && "descriptor flags are impossible");
    CallResult<PseudoHandle<>> key = toPropertyKey(runtime, lv.key);
    if (key == ExecutionStatus::EXCEPTION)
      return ExecutionStatus::EXCEPTION;
    lv.key = std::move(*key);
    return JSProxy::getComputed(propObj, runtime, lv.key, receiver);
  }
}

CallResult<PseudoHandle<>> JSObject::getIndexWithoutValue_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    Handle<> receiver) {
  assert(
      selfHandle->indexedStorageIsAuthoritative(runtime) &&
      "a named property may have the index");
  const HiddenClass *clazz = selfHandle->getClass(runtime);
  const bool mayBeAccessor =
      LLVM_UNLIKELY(clazz->isSparseIndexed()) && clazz->getMayHaveAccessor();
  return getComputedFromChain_RJS(
      selfHandle, runtime, nameValHandle, receiver, !mayBeAccessor);
}

CallResult<PseudoHandle<>> JSObject::getComputedWithReceiver_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    Handle<> receiver) {
  // Try an own data property named by a uniqued string first. For a string
  // key the slow path starts with this same lookup of a named property on
  // the object itself, after converting the key, and returns the slot of a
  // data property it finds; the receiver does not matter to one. Nothing
  // here allocates.
  {
    NamedPropertyDescriptor desc;
    OptValue<bool> found = tryGetOwnNamedDescriptorOfKeyFast(
        *selfHandle, runtime, *nameValHandle, desc);
    if (found && *found && LLVM_LIKELY(!desc.flags.accessor)) {
      return createPseudoHandle(
          getNamedSlotValueUnsafe(*selfHandle, runtime, desc)
              .unboxToHV(runtime));
    }
  }

  // Then try the numeric fast path: no "index-like" properties and the
  // "name" already is a valid integer index.
  if (selfHandle->indexedStorageIsAuthoritative(runtime)) {
    if (auto arrayIndex = toArrayIndexFastPath(*nameValHandle)) {
      // Do we have this value present in our array storage? If so, return it.
      PseudoHandle<> ourValue =
          createPseudoHandle(getOwnIndexed(selfHandle, runtime, *arrayIndex));
      if (LLVM_LIKELY(!ourValue->isEmpty()))
        return ourValue;
      return getIndexWithoutValue_RJS(
          selfHandle, runtime, nameValHandle, receiver);
    }
  }

  return getComputedFromChain_RJS(
      selfHandle, runtime, nameValHandle, receiver, false);
}

CallResult<bool> JSObject::hasNamed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name) {
  NamedPropertyDescriptor desc;
  JSObject *propObj = getNamedDescriptorUnsafe(selfHandle, runtime, name, desc);
  if (propObj == nullptr) {
    return false;
  }
  if (LLVM_UNLIKELY(desc.flags.proxyObject)) {
    struct : public Locals {
      PinnedValue<JSObject> proxy;
    } lv;
    LocalsRAII lraii(runtime, &lv);
    lv.proxy = propObj;
    return JSProxy::hasNamed(lv.proxy, runtime, name);
  }
  return true;
}

/// The part of \c JSObject::hasNamedOrIndexed for the array index that \p name
/// is, if \c haveOwnIndexed has not found that element in \p selfHandle. This
/// is out of line, and does not take the index, so that finding the element
/// does not pay for the locals or for keeping the index.
LLVM_ATTRIBUTE_NOINLINE
static CallResult<bool> hasIndexAfterOwnMiss(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
    PinnedValue<> index;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  const uint32_t index = *runtime.getIdentifierTable().symbolToArrayIndex(name);
  lv.obj = *selfHandle;
  // Here, obj does not have the element. In an array, only an element can have
  // this name, so continue with the prototype.
  while (vmisa<ArrayImpl>(*lv.obj)) {
    assert(
        lv.obj->indexedStorageIsAuthoritative(runtime) &&
        "an element must not be a named property");
    lv.obj = lv.obj->getParent(runtime);
    if (!*lv.obj)
      return false;
    if (JSObject::haveOwnIndexed(lv.obj, runtime, index))
      return true;
  }
  lv.index = HermesValue::encodeTrustedNumberValue(index);
  return JSObject::hasComputed(lv.obj, runtime, lv.index);
}

CallResult<bool> JSObject::hasNamedOrIndexed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name) {
  if (LLVM_UNLIKELY(selfHandle->hasIndexedStorageOrIsProxy(runtime))) {
    // Note that symbolToArrayIndex can be satisfied without materializing the
    // Identifier.
    if (auto nameAsIndex =
            runtime.getIdentifierTable().symbolToArrayIndex(name)) {
      // A Proxy never has an element of its own.
      if (haveOwnIndexed(selfHandle.get(), runtime, *nameAsIndex))
        return true;
      // Returning this result directly adds an instruction to every other path:
      // clang then merges it with the one of JSProxy::hasNamed().
      auto res = hasIndexAfterOwnMiss(selfHandle, runtime, name);
      if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      return *res;
    }
    // The object may have indexed properties, but the symbol is not index-like.
    // Fall through to hasNamed().
  }
  return hasNamed(selfHandle, runtime, name);
}

/// The part of \c JSObject::hasComputed after its fast path: search the
/// prototype chain.
/// \param skipSelf as for \c getComputedFromChain_RJS.
LLVM_ATTRIBUTE_ALWAYS_INLINE
inline static CallResult<bool> hasComputedInChain(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    bool skipSelf) {
  // If nameValHandle is an object, we should convert it to string now,
  // because toString may have side-effect, and we want to do this only
  // once.
  struct : public Locals {
    PinnedValue<> key;
    PinnedValue<SymbolID> descSym;
    PinnedValue<JSObject> propObj;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);
  ComputedPropertyDescWithSymStorage desc{lv.descSym};
  MutableHandle<JSObject> propObj{lv.propObj};
  if (skipSelf) {
    // A TypedArray does not have an index out of its range, whatever its
    // prototypes have.
    if (vmisa<JSTypedArrayBase>(*selfHandle))
      return false;
    lv.propObj = selfHandle->getParent(runtime);
    if (!*lv.propObj)
      return false;
  }
  if (JSObject::getComputedPrimitiveDescriptor(
          skipSelf ? Handle<JSObject>(lv.propObj) : selfHandle,
          runtime,
          lv.key,
          propObj,
          desc) == ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  // This also covers a numeric key that a typed array in the chain does not
  // have.
  if (!propObj) {
    return false;
  }
  if (LLVM_UNLIKELY(desc.flags.proxyObject)) {
    CallResult<PseudoHandle<>> key = toPropertyKey(runtime, lv.key);
    if (key == ExecutionStatus::EXCEPTION)
      return ExecutionStatus::EXCEPTION;
    lv.key = std::move(*key);
    return JSProxy::hasComputed(propObj, runtime, lv.key);
  }
  // For compatibility with polyfills we want to pretend that all HostObject
  // properties are "own" properties in 'in'. Since there is no way to check for
  // a HostObject property, we must always assume success. In practice the
  // property name would have been obtained from enumerating the properties in
  // JS code that looks something like this:
  //    for(key in hostObj) {
  //      if (key in hostObj)
  //        ...
  //    }
  return true;
}

/// The part of \c JSObject::hasComputed for an array index that \p selfHandle
/// does not have in its indexed storage. No named property can have it either,
/// so continue with the prototype. This is out of line so that other keys and
/// objects do not pay for it.
LLVM_ATTRIBUTE_NOINLINE
static CallResult<bool> prototypeHasIndex(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle) {
  assert(
      selfHandle->indexedStorageIsAuthoritative(runtime) &&
      "a named property may have the index");
  return hasComputedInChain(selfHandle, runtime, nameValHandle, true);
}

CallResult<bool> JSObject::hasComputed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle) {
  // Try the fast-path first: no "index-like" properties and the "name" already
  // is a valid integer index.
  if (selfHandle->indexedStorageIsAuthoritative(runtime)) {
    if (auto arrayIndex = toArrayIndexFastPath(*nameValHandle)) {
      // Do we have this value present in our array storage? If so, return true.
      if (haveOwnIndexed(selfHandle.get(), runtime, *arrayIndex)) {
        return true;
      }
      // Returning this result directly adds an instruction to every other path:
      // clang then merges it with the one of JSProxy::hasComputed().
      auto res = prototypeHasIndex(selfHandle, runtime, nameValHandle);
      if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      return *res;
    }
  }

  return hasComputedInChain(selfHandle, runtime, nameValHandle, false);
}

static ExecutionStatus raiseErrorForOverridingStaticBuiltin(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name) {
  struct : public Locals {
    PinnedValue<StringPrimitive> methodName;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.methodName = runtime.getStringPrimFromSymbolID(name);
  // If the 'name' property does not exist or is an accessor, we don't display
  // the name.
  NamedPropertyDescriptor desc;
  auto *obj = JSObject::getNamedDescriptorPredefined(
      selfHandle, runtime, Predefined::name, desc);
  assert(
      !selfHandle->isProxyObject(runtime) &&
      "raiseErrorForOverridingStaticBuiltin cannot be used with proxy objects");

  if (!obj || desc.flags.accessor) {
    return runtime.raiseTypeError(
        TwineChar16("Attempting to override read-only builtin method '") +
        TwineChar16(lv.methodName.get()) + "'");
  }

  // Display the name property of the builtin object if it is a string.
  auto objNameRes =
      JSObject::getNamedSlotValue(createPseudoHandle(obj), runtime, desc);
  if (LLVM_UNLIKELY(objNameRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  PseudoHandle<StringPrimitive> objName =
      PseudoHandle<StringPrimitive>::dyn_vmcast(std::move(*objNameRes));
  if (!objName) {
    return runtime.raiseTypeError(
        TwineChar16("Attempting to override read-only builtin method '") +
        TwineChar16(lv.methodName.get()) + "'");
  }

  return runtime.raiseTypeError(
      TwineChar16("Attempting to override read-only builtin method '") +
      TwineChar16(objName.get()) + "." + TwineChar16(lv.methodName.get()) +
      "'");
}

CallResult<bool> JSObject::putNamedWithReceiver_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    Handle<> valueHandle,
    Handle<> receiver,
    PropOpFlags opFlags,
    RuntimeModule *runtimeModule,
    SHUnit *unit,
    WritePropertyCacheEntry *cacheEntry) {
  NamedPropertyDescriptor desc;

  // Look for the property in this object or along the prototype chain.
  // `name` will not be freed before this function returns,
  // so it will outlive the lifetime of `desc`.
  JSObject *propObj = getNamedDescriptorUnsafe(selfHandle, runtime, name, desc);

  // If the property exists (or, we hit a proxy/hostobject on the way
  // up the chain)
  if (propObj) {
    // Get the simple case out of the way: If the property already
    // exists on selfHandle, is not an accessor, selfHandle and
    // receiver are the same, selfHandle is not a host
    // object/proxy/internal setter, and the property is writable,
    // just write into the same slot.

    if (LLVM_LIKELY(
            *selfHandle == propObj &&
            selfHandle.getHermesValue().getRaw() == receiver->getRaw() &&
            !desc.flags.accessor && !desc.flags.internalSetter &&
            !desc.flags.hostObject && !desc.flags.proxyObject &&
            desc.flags.writable)) {
      auto shv = SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
      setNamedSlotValueUnsafe(*selfHandle, runtime, desc, shv);
      return true;
    }
  }

  // Slow path.
  struct : public Locals {
    PinnedValue<Callable> setter;
    PinnedValue<JSObject> proxy;
    PinnedValue<JSObject> receiver;
    PinnedValue<> nameVal;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  if (propObj) {
    if (LLVM_UNLIKELY(desc.flags.accessor)) {
      auto *accessor = vmcast<PropertyAccessor>(
          getNamedSlotValueUnsafe(propObj, runtime, desc).getObject(runtime));

      // If it is a read-only accessor, fail.
      if (!accessor->setter) {
        if (opFlags.getThrowOnError()) {
          return raiseErrorForSymbolName(
              runtime,
              false,
              "Cannot assign to property '",
              name,
              "' which has only a getter");
        }
        return false;
      }

      // Execute the accessor on this object.
      lv.setter = accessor->setter.getNonNull(runtime);
      if (Callable::executeCall1(lv.setter, runtime, receiver, *valueHandle) ==
          ExecutionStatus::EXCEPTION) {
        return ExecutionStatus::EXCEPTION;
      }
      return true;
    }

    if (LLVM_UNLIKELY(desc.flags.proxyObject)) {
      lv.proxy = propObj;
      CallResult<bool> setRes =
          JSProxy::setNamed(lv.proxy, runtime, name, valueHandle, receiver);
      if (LLVM_UNLIKELY(setRes == ExecutionStatus::EXCEPTION)) {
        return ExecutionStatus::EXCEPTION;
      }
      if (!*setRes && opFlags.getThrowOnError()) {
        return raiseErrorForSymbolName(
            runtime,
            false,
            "Proxy set returned false for property '",
            name,
            "'");
      }
      return setRes;
    }

    if (LLVM_UNLIKELY(!desc.flags.writable)) {
      if (desc.flags.staticBuiltin) {
        return raiseErrorForOverridingStaticBuiltin(selfHandle, runtime, name);
      }
      if (opFlags.getThrowOnError()) {
        return raiseErrorForSymbolName(
            runtime, false, "Cannot assign to read-only property '", name, "'");
      }
      return false;
    }

    if (*selfHandle == propObj && desc.flags.internalSetter &&
        selfHandle.getHermesValue().getRaw() == receiver->getRaw()) {
      return internalSetter(
          selfHandle, runtime, name, desc, valueHandle, opFlags);
    }
  }

  if (LLVM_UNLIKELY(desc.flags.endsAtTypedArray))
    return putInvalidIndex_RJS(selfHandle, runtime, receiver, valueHandle);

  // The property does not exist as an conventional own property on
  // this object.

  lv.receiver = *selfHandle;
  MutableHandle<JSObject> receiverHandle{lv.receiver};
  if (selfHandle.getHermesValue().getRaw() != receiver->getRaw() ||
      receiverHandle->isHostObject(runtime) ||
      receiverHandle->isProxyObject(runtime)) {
    if (selfHandle.getHermesValue().getRaw() != receiver->getRaw()) {
      receiverHandle = dyn_vmcast<JSObject>(*receiver);
    }
    if (!receiverHandle) {
      if (opFlags.getThrowOnError()) {
        return raiseErrorForSymbolName(
            runtime,
            false,
            "Cannot assign to property '",
            name,
            "' of a primitive receiver");
      }
      return false;
    }

    if (getOwnNamedDescriptor(receiverHandle, runtime, name, desc)) {
      if (LLVM_UNLIKELY(desc.flags.accessor || !desc.flags.writable)) {
        if (opFlags.getThrowOnError()) {
          return raiseErrorForSymbolName(
              runtime,
              false,
              "Cannot assign to read-only property '",
              name,
              "' of the receiver");
        }
        return false;
      }

      assert(
          !receiverHandle->isHostObject(runtime) &&
          !receiverHandle->isProxyObject(runtime) &&
          "getOwnNamedDescriptor never sets hostObject or proxyObject flags");
      if (LLVM_UNLIKELY(desc.flags.internalSetter)) {
        return internalSetter(
            receiverHandle, runtime, name, desc, valueHandle, opFlags);
      }
      auto shv = SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
      setNamedSlotValueUnsafe(*receiverHandle, runtime, desc, shv);
      return true;
    }

    // A typed array as the receiver cannot get a property with this name.
    if (LLVM_UNLIKELY(receiverHandle->getClass(runtime)->isTypedArray()) &&
        isNumericIndex(runtime, name)) {
      if (opFlags.getThrowOnError()) {
        return raiseErrorForSymbolName(
            runtime,
            false,
            "Cannot assign to '",
            name,
            "', which is not a valid index of the typed array");
      }
      return false;
    }

    // Now deal with host and proxy object cases.  We need to call
    // getOwnComputedPrimitiveDescriptor because it knows how to call
    // the [[getOwnProperty]] Proxy impl if needed.
    if (LLVM_UNLIKELY(
            receiverHandle->isHostObject(runtime) ||
            receiverHandle->isProxyObject(runtime))) {
      if (receiverHandle->isHostObject(runtime)) {
        return vmcast<HostObject>(receiverHandle.get())
            ->set(name, *valueHandle);
      }
      ComputedPropertyDescriptor desc;
      // getOwnComputedPrimitiveDescriptor and JSProxy::defineOwnProperty expect
      // the key to be passed in as a primitive string value rather than a
      // symbol, if it actually did come from a string.
      if (name.isUniqued()) {
        lv.nameVal = HermesValue::encodeStringValue(
            runtime.getStringPrimFromSymbolID(name));
      } else {
        lv.nameVal = HermesValue::encodeSymbolValue(name);
      }
      Handle<> nameValHandle = lv.nameVal;
      CallResult<bool> descDefinedRes = getOwnComputedPrimitiveDescriptor(
          receiverHandle, runtime, nameValHandle, IgnoreProxy::No, desc);
      if (LLVM_UNLIKELY(descDefinedRes == ExecutionStatus::EXCEPTION)) {
        return ExecutionStatus::EXCEPTION;
      }
      DefinePropertyFlags dpf;
      if (*descDefinedRes) {
        if (LLVM_UNLIKELY(desc.flags.accessor || !desc.flags.writable)) {
          if (opFlags.getThrowOnError()) {
            return raiseErrorForSymbolName(
                runtime,
                false,
                "Cannot assign to read-only property '",
                name,
                "' of the receiver");
          }
          return false;
        }
        dpf.setValue = 1;
      } else {
        dpf = DefinePropertyFlags::getDefaultNewPropertyFlags();
      }
      return JSProxy::defineOwnProperty(
          receiverHandle, runtime, nameValHandle, dpf, valueHandle, opFlags);
    }
  }

  // Does the caller require it to exist?
  if (LLVM_UNLIKELY(opFlags.getMustExist())) {
    return raiseErrorForSymbolName(
        runtime, true, "Property '", name, "' doesn't exist");
  }

  // Add a new property.

  return addOwnProperty(
      receiverHandle,
      runtime,
      name,
      DefinePropertyFlags::getDefaultNewPropertyFlags(),
      valueHandle,
      opFlags,
      runtimeModule,
      unit,
      cacheEntry);
}

CallResult<bool> JSObject::putNamedOrIndexed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    Handle<> valueHandle,
    PropOpFlags opFlags) {
  if (LLVM_UNLIKELY(selfHandle->hasIndexedStorageOrIsProxy(runtime))) {
    // Note that symbolToArrayIndex can be satisfied without materializing the
    // Identifier.
    if (auto nameAsIndex =
            runtime.getIdentifierTable().symbolToArrayIndex(name)) {
      struct : public Locals {
        PinnedValue<> index;
      } lv;
      LocalsRAII lraii(runtime, &lv);
      lv.index = HermesValue::encodeTrustedNumberValue(*nameAsIndex);
      return putComputed_RJS(
          selfHandle, runtime, lv.index, valueHandle, opFlags);
    }
    // The object may have indexed properties, but the symbol is not index-like.
    // Fall through to putNamed().
  }
  return putNamed_RJS(selfHandle, runtime, name, valueHandle, opFlags);
}

/// \return true if the `length` of \p array is writable.
static bool isLengthWritable(Handle<JSArray> array, Runtime &runtime) {
  NamedPropertyDescriptor desc;
  bool present = JSObject::getOwnNamedDescriptor(
      array, runtime, Predefined::getSymbolID(Predefined::length), desc);
  (void)present;
  assert(present && ".length must be present in JSArray");
  return desc.flags.writable;
}

CallResult<SetExistingResult> defaultSetExistingOwnIndexed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    uint32_t index,
    Handle<> value) {
  if (!JSObject::haveOwnIndexed(selfHandle, runtime, index))
    return SetExistingResult::Absent;
  auto res = JSObject::setOwnIndexed(selfHandle, runtime, index, value);
  if (LLVM_UNLIKELY(res == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  return *res ? SetExistingResult::Done : SetExistingResult::ReadOnly;
}

CallResult<bool> JSObject::putNewElement(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    uint32_t arrayIndex,
    Handle<> value,
    PropOpFlags opFlags) {
  CallResult<bool> result{false};
  auto arrayHandle = Handle<JSArray>::dyn_vmcast(selfHandle);
  if (arrayHandle && arrayIndex >= JSArray::getLength(*arrayHandle, runtime)) {
    // We need to update the array's ".length" property too.
    if (LLVM_UNLIKELY(!isLengthWritable(arrayHandle, runtime))) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "Cannot assign to read-only property 'length'");
      }
      return false;
    }

    result = JSArray::putNewElementAndLength(
        arrayHandle,
        runtime,
        arrayIndex,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        value);
  } else if (selfHandle->getClass(runtime)->isSparseIndexed()) {
    // setOwnIndexed() would look for the element first.
    if (LLVM_UNLIKELY(
            ArrayImpl::addSparseElement(
                Handle<ArrayImpl>::vmcast(selfHandle),
                runtime,
                arrayIndex,
                value) == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    return true;
  } else {
    result = setOwnIndexed(selfHandle, runtime, arrayIndex, value);
  }
  if (LLVM_UNLIKELY(result == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  if (LLVM_LIKELY(*result))
    return true;

  if (opFlags.getThrowOnError()) {
    // TODO: better message.
    return runtime.raiseTypeError("Cannot assign to read-only property");
  }
  return false;
}

LLVM_ATTRIBUTE_ALWAYS_INLINE
inline CallResult<bool> JSObject::putComputedFromChain_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    Handle<> valueHandle,
    Handle<> receiver,
    PropOpFlags opFlags,
    OptValue<uint32_t> absentIndex) {
  assert(
      (!absentIndex ||
       selfHandle.getHermesValue().getRaw() == receiver->getRaw()) &&
      "the object must be the receiver");
  // If nameValHandle is an object, we should convert it to string now,
  // because toString may have side-effect, and we want to do this only
  // once.
  struct : public Locals {
    PinnedValue<> key;
    PinnedValue<SymbolID> id;
    PinnedValue<SymbolID> descSym;
    PinnedValue<JSObject> propObj;
    PinnedValue<Callable> setter;
    PinnedValue<JSObject> receiver;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  if (absentIndex) {
    lv.key = *nameValHandle;
  } else {
    auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
    if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    lv.key = std::move(*converted);
  }
  ComputedPropertyDescWithSymStorage desc{lv.descSym};

  // Look for the property in this object or along the prototype chain.
  MutableHandle<JSObject> propObj{lv.propObj};
  if (absentIndex)
    lv.propObj = selfHandle->getParent(runtime);
  if ((!absentIndex || *lv.propObj) &&
      LLVM_UNLIKELY(
          getComputedPrimitiveDescriptor(
              absentIndex ? Handle<JSObject>(lv.propObj) : selfHandle,
              runtime,
              lv.key,
              propObj,
              desc) == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  // If the property exists (or, we hit a proxy/hostobject on the way
  // up the chain)
  if (propObj) {
    // Get the simple case out of the way: If the property already
    // exists on selfHandle, is not an accessor, selfHandle and
    // receiver are the same, selfHandle is not a host
    // object/proxy/internal setter, and the property is writable,
    // just write into the same slot.

    if (LLVM_LIKELY(
            selfHandle == propObj &&
            selfHandle.getHermesValue().getRaw() == receiver->getRaw() &&
            !desc.flags.accessor && !desc.flags.internalSetter &&
            !desc.flags.hostObject && !desc.flags.proxyObject &&
            desc.flags.writable)) {
      if (LLVM_UNLIKELY(
              setComputedSlotValueUnsafe(
                  selfHandle, runtime, desc, valueHandle) ==
              ExecutionStatus::EXCEPTION)) {
        return ExecutionStatus::EXCEPTION;
      }
      // Record the property. The original key, not the converted one: an
      // object key is not a string and records nothing.
      runtime.getComputedPropertyCache().fillSlot(
          runtime,
          selfHandle->getClass(runtime),
          *nameValHandle,
          desc.flags,
          desc.slot);
      return true;
    }

    // Is it an accessor?
    if (LLVM_UNLIKELY(desc.flags.accessor)) {
      auto *accessor = vmcast<PropertyAccessor>(
          getComputedSlotValueUnsafe(propObj, runtime, desc));

      // If it is a read-only accessor, fail.
      if (!accessor->setter) {
        if (opFlags.getThrowOnError()) {
          return runtime.raiseTypeErrorForValue(
              "Cannot assign to property ", lv.key, " which has only a getter");
        }
        return false;
      }

      // Execute the accessor on this object.
      lv.setter = accessor->setter.getNonNull(runtime);
      if (Callable::executeCall1(
              lv.setter, runtime, receiver, valueHandle.get()) ==
          ExecutionStatus::EXCEPTION) {
        return ExecutionStatus::EXCEPTION;
      }
      return true;
    }

    if (LLVM_UNLIKELY(desc.flags.proxyObject)) {
      CallResult<PseudoHandle<>> key = toPropertyKey(runtime, lv.key);
      if (key == ExecutionStatus::EXCEPTION)
        return ExecutionStatus::EXCEPTION;
      lv.key = std::move(*key);
      CallResult<bool> setRes =
          JSProxy::setComputed(propObj, runtime, lv.key, valueHandle, receiver);
      if (LLVM_UNLIKELY(setRes == ExecutionStatus::EXCEPTION)) {
        return ExecutionStatus::EXCEPTION;
      }
      if (!*setRes && opFlags.getThrowOnError()) {
        // TODO: better message.
        return runtime.raiseTypeError(
            TwineChar16("Proxy trap returned false for property"));
      }
      return setRes;
    }

    if (LLVM_UNLIKELY(!desc.flags.writable)) {
      if (desc.flags.staticBuiltin) {
        LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);
        return raiseErrorForOverridingStaticBuiltin(
            selfHandle, runtime, *lv.id);
      }
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeErrorForValue(
            "Cannot assign to read-only property ", lv.key, "");
      }
      return false;
    }

    if (selfHandle == propObj && desc.flags.internalSetter &&
        selfHandle.getHermesValue().getRaw() == receiver->getRaw()) {
      LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);
      return internalSetter(
          selfHandle,
          runtime,
          *lv.id,
          desc.castToNamedPropertyDescriptorRef(),
          valueHandle,
          opFlags);
    }
  }

  if (LLVM_UNLIKELY(desc.flags.endsAtTypedArray))
    return putInvalidIndex_RJS(selfHandle, runtime, receiver, valueHandle);

  // The property does not exist as an conventional own property on
  // this object.

  lv.receiver = *selfHandle;
  MutableHandle<JSObject> receiverHandle{lv.receiver};
  if (!absentIndex &&
      (selfHandle.getHermesValue().getRaw() != receiver->getRaw() ||
       receiverHandle->isHostObject(runtime) ||
       receiverHandle->isProxyObject(runtime))) {
    if (selfHandle.getHermesValue().getRaw() != receiver->getRaw()) {
      receiverHandle = dyn_vmcast<JSObject>(*receiver);
    }
    if (!receiverHandle) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeErrorForValue(
            "Cannot assign to property ", lv.key, " of a primitive receiver");
      }
      return false;
    }
    ComputedPropertyDescriptor existingDesc;
    CallResult<bool> descDefinedRes = getOwnComputedPrimitiveDescriptor(
        receiverHandle, runtime, lv.key, IgnoreProxy::No, existingDesc);
    if (LLVM_UNLIKELY(descDefinedRes == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    DefinePropertyFlags dpf;
    if (*descDefinedRes) {
      if (LLVM_UNLIKELY(
              existingDesc.flags.accessor || !existingDesc.flags.writable)) {
        if (opFlags.getThrowOnError()) {
          return runtime.raiseTypeErrorForValue(
              "Cannot assign to read-only property ",
              lv.key,
              " of the receiver");
        }
        return false;
      }

      if (LLVM_LIKELY(
              !existingDesc.flags.internalSetter &&
              !receiverHandle->isHostObject(runtime) &&
              !receiverHandle->isProxyObject(runtime))) {
        if (LLVM_UNLIKELY(
                setComputedSlotValueUnsafe(
                    receiverHandle, runtime, existingDesc, valueHandle) ==
                ExecutionStatus::EXCEPTION)) {
          return ExecutionStatus::EXCEPTION;
        }
        return true;
      }
    }

    // At this point, either the descriptor exists on the receiver,
    // but it's a corner case; or, there was no descriptor.
    if (LLVM_UNLIKELY(
            existingDesc.flags.internalSetter ||
            receiverHandle->isHostObject(runtime) ||
            receiverHandle->isProxyObject(runtime))) {
      // If putComputed is called on a proxy whose target's prototype
      // is an array with a propname of 'length', then internalSetter
      // will be true, and the receiver will be a proxy.  In that case,
      // proxy wins.
      if (receiverHandle->isProxyObject(runtime)) {
        if (*descDefinedRes) {
          dpf.setValue = 1;
        } else {
          dpf = DefinePropertyFlags::getDefaultNewPropertyFlags();
        }
        return JSProxy::defineOwnProperty(
            receiverHandle, runtime, lv.key, dpf, valueHandle, opFlags);
      }
      LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);
      if (existingDesc.flags.internalSetter) {
        return internalSetter(
            receiverHandle,
            runtime,
            *lv.id,
            existingDesc.castToNamedPropertyDescriptorRef(),
            valueHandle,
            opFlags);
      }
      assert(
          receiverHandle->isHostObject(runtime) &&
          "descriptor flags are impossible");
      return vmcast<HostObject>(receiverHandle.get())
          ->set(*lv.id, *valueHandle);
    }
  }

  /// Can we add more properties?
  if (LLVM_UNLIKELY(receiverHandle->getClass(runtime)->mayRefuseProperties())) {
    if (!receiverHandle->isExtensible(runtime)) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "cannot add a new property"); // TODO: better message.
      }
      return false;
    }
    // This is a typed array.
    LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);
    if (isNumericIndex(runtime, *lv.id))
      return refuseInvalidIndex(runtime, lv.key, opFlags);
  }

  if (absentIndex)
    return putNewElement(
        selfHandle, runtime, *absentIndex, valueHandle, opFlags);

  // If we have indexed storage we must check whether the property is an index,
  // and if it is, store it in indexed storage.
  if (receiverHandle->hasIndexedStorage(runtime)) {
    OptValue<uint32_t> arrayIndex;
    StringPrimitive *strPrim = nullptr;
    TO_ARRAY_INDEX(runtime, lv.key, strPrim, arrayIndex);
    if (arrayIndex) {
      return putNewElement(
          receiverHandle, runtime, *arrayIndex, valueHandle, opFlags);
    }
  }

  LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);

  // Add a new named property. With a uniqued string key and the object as
  // its own receiver, record the add in the computed property cache. A
  // uniqued key's SymbolID is the identifier for its content, which is id.
  bool cacheComputedAdd =
      selfHandle.getHermesValue().getRaw() == receiver->getRaw() &&
      nameValHandle->isString() && nameValHandle->getString()->isUniqued();
  assert(
      (!cacheComputedAdd ||
       nameValHandle->getString()->getUniqueID(runtime) == *lv.id) &&
      "a uniqued key must name id");
  // This is addOwnProperty with the default new-property flags, called
  // directly: the receiver was found extensible above, and nothing since
  // can change that, so addOwnProperty's extensibility check would pass.
  if (LLVM_UNLIKELY(
          addOwnPropertyImpl(
              receiverHandle,
              runtime,
              *lv.id,
              PropertyFlags::defaultNewNamedPropertyFlags(),
              valueHandle,
              nullptr,
              nullptr,
              nullptr,
              cacheComputedAdd) == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  return true;
}

CallResult<bool> JSObject::putAbsentElement_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    uint32_t arrayIndex,
    Handle<> nameValHandle,
    Handle<> valueHandle,
    PropOpFlags opFlags) {
  assert(
      selfHandle->indexedStorageIsAuthoritative(runtime) &&
      "a named property may have the index");
  return putComputedFromChain_RJS(
      selfHandle,
      runtime,
      nameValHandle,
      valueHandle,
      selfHandle,
      opFlags,
      arrayIndex);
}

CallResult<bool> JSObject::putComputedWithReceiver_RJS(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    Handle<> valueHandle,
    Handle<> receiver,
    PropOpFlags opFlags) {
  assert(
      !opFlags.getMustExist() &&
      "mustExist flag cannot be used with computed properties");

  // Try the computed property cache first: a string key and the object as
  // its own receiver. The probe comes before the value is encoded, so that
  // a put the cache does not serve pays no encode. A value that encodes
  // without allocating is stored through the entry found. A value
  // encodeHermesValue would box (a double that does not fit in HV32, or any
  // number under Handle-SAN) is encoded with an allocation, and a
  // collection there can empty the entry (its class moved or died, or an
  // Add entry's result class died). If that result class was the last
  // holder of the key's name, the collection also frees the key's SymbolID
  // and clears its uniqued bit. So the probe, which tests the bit, takes the
  // name and reads the object's class, is repeated after the encode, and
  // its entry tested again. Nothing allocates between the last probe and
  // the store.
  if (nameValHandle->isString() &&
      selfHandle.getHermesValue().getRaw() == receiver->getRaw()) {
    using CPCEntry = ComputedPropertyCache::Entry;
    ComputedPropertyCache &cache = runtime.getComputedPropertyCache();
    // \return true if the entry \p e can serve the put.
    auto usable = [&runtime](const CPCEntry *e) {
      if (!e)
        return false;
      if (e->getKind() == ComputedPropertyCache::Kind::Slot)
        return (bool)e->writable;
      // No object on the prototype chain has changed since the add was
      // recorded.
      return e->parentEpoch == runtime.getFullParentCacheEpoch();
    };
    const CPCEntry *entry = cache.probe(runtime, *selfHandle, *nameValHandle);
    if (usable(entry)) {
      OptValue<SmallHermesValue> tried =
          SmallHermesValue::tryEncodeHermesValueNoAlloc(*valueHandle, runtime);
      // A single store for both encodes: with two, clang outlines the store
      // and the served put pays a call. The encode that may allocate and
      // the second probe run only when tryEncodeHermesValueNoAlloc failed.
      SmallHermesValue shv = LLVM_LIKELY(tried)
          ? *tried
          : SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
      if (LLVM_UNLIKELY(!tried))
        entry = cache.probe(runtime, *selfHandle, *nameValHandle);
      if (LLVM_LIKELY(tried) || usable(entry)) {
        if (entry->getKind() == ComputedPropertyCache::Kind::Slot) {
          setNamedSlotValueUnsafe(*selfHandle, runtime, entry->slot, shv);
        } else {
          // addNewOwnPropertyInSlot installs the class before it
          // allocates, and roots the value itself.
          addNewOwnPropertyInSlot(
              *selfHandle,
              runtime,
              entry->resultClazz.getNonNull(runtime, runtime.getHeap()),
              entry->slot,
              shv);
        }
        return true;
      }
    }
  }

  // Then try the numeric fast path: no "index-like" properties, the "name"
  // already is a valid integer index, and selfHandle and receiver are the
  // same.
  if (selfHandle->indexedStorageIsAuthoritative(runtime)) {
    if (auto arrayIndex = toArrayIndexFastPath(*nameValHandle)) {
      if (selfHandle.getHermesValue().getRaw() == receiver->getRaw()) {
        auto result = setExistingOwnIndexed(
            selfHandle, runtime, *arrayIndex, valueHandle);
        if (LLVM_UNLIKELY(result == ExecutionStatus::EXCEPTION))
          return ExecutionStatus::EXCEPTION;
        if (LLVM_LIKELY(*result == SetExistingResult::Done))
          return true;
        if (LLVM_LIKELY(*result == SetExistingResult::Absent)) {
          return putAbsentElement_RJS(
              selfHandle,
              runtime,
              *arrayIndex,
              nameValHandle,
              valueHandle,
              opFlags);
        }
        if (*result == SetExistingResult::ReadOnly) {
          if (opFlags.getThrowOnError()) {
            // TODO: better message.
            return runtime.raiseTypeError(
                "Cannot assign to read-only property");
          }
          return false;
        }
        // The element decides what happens. Look it up again below.
      }
    }
  }

  return putComputedFromChain_RJS(
      selfHandle,
      runtime,
      nameValHandle,
      valueHandle,
      receiver,
      opFlags,
      llvh::None);
}

CallResult<bool> JSObject::deleteNamed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropOpFlags opFlags) {
  assert(
      !opFlags.getMustExist() && "mustExist cannot be specified when deleting");

  // Find the property by name.
  NamedPropertyDescriptor desc;
  auto pos = findProperty(selfHandle, runtime, name, desc);

  // If the property doesn't exist in this object, return success.
  if (!pos) {
    if (LLVM_LIKELY(
            !selfHandle->isLazy(runtime) &&
            !selfHandle->isProxyObject(runtime))) {
      return true;
    } else if (selfHandle->isLazy(runtime)) {
      // object is lazy, initialize and read again.
      initializeLazyObject(runtime, selfHandle);
      pos = findProperty(selfHandle, runtime, name, desc);
      if (!pos) // still not there, return true.
        return true;
    } else {
      assert(
          selfHandle->isProxyObject(runtime) && "object flags are impossible");
      return proxyOpFlags(
          runtime,
          opFlags,
          "Proxy delete returned false",
          JSProxy::deleteNamed(selfHandle, runtime, name));
    }
  }
  // If the property isn't configurable, fail.
  if (LLVM_UNLIKELY(!desc.flags.configurable)) {
    if (opFlags.getThrowOnError()) {
      return raiseErrorForSymbolName(
          runtime, false, "Property '", name, "' is not configurable");
    }
    return false;
  }

  // Clear the deleted property value to prevent memory leaks.
  setNamedSlotValueUnsafe(
      *selfHandle, runtime, desc, SmallHermesValue::encodeEmptyValue());

  // Perform the actual deletion.
  JSObject::replaceClass(selfHandle, runtime, [&](Handle<HiddenClass> clazz) {
    return HiddenClass::deleteProperty(clazz, runtime, *pos);
  });

  return true;
}

CallResult<bool> JSObject::deleteNamedOrIndexed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropOpFlags opFlags) {
  if (LLVM_UNLIKELY(selfHandle->hasIndexedStorageOrIsProxy(runtime))) {
    // Note that symbolToArrayIndex can be satisfied without materializing the
    // Identifier.
    if (auto nameAsIndex =
            runtime.getIdentifierTable().symbolToArrayIndex(name)) {
      struct : public Locals {
        PinnedValue<> index;
      } lv;
      LocalsRAII lraii(runtime, &lv);
      lv.index = HermesValue::encodeTrustedNumberValue(*nameAsIndex);
      return deleteComputed(selfHandle, runtime, lv.index, opFlags);
    }
    // The object may have indexed properties, but the symbol is not index-like.
    // Fall through to deleteNamed().
  }
  return deleteNamed(selfHandle, runtime, name, opFlags);
}

CallResult<bool> JSObject::deleteComputed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    PropOpFlags opFlags) {
  assert(
      !opFlags.getMustExist() && "mustExist cannot be specified when deleting");

  // If nameValHandle is an object, we should convert it to string now,
  // because toString may have side-effect, and we want to do this only
  // once.
  struct : public Locals {
    PinnedValue<> key;
    PinnedValue<SymbolID> id;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.key = std::move(*converted);

  // If the name is a valid integer array index, store it here.
  OptValue<uint32_t> arrayIndex;

  // If we have indexed storage, we must attempt to convert the name to array
  // index, even if the conversion is expensive.
  if (selfHandle->hasIndexedStorage(runtime)) {
    StringPrimitive *strPrim = nullptr;
    TO_ARRAY_INDEX(runtime, lv.key, strPrim, arrayIndex);
  }

  // Try the fast-path first: the "name" is a valid array index and we don't
  // have "index-like" named properties.
  if (arrayIndex && selfHandle->indexedStorageIsAuthoritative(runtime)) {
    // Delete the indexed property.
    if (deleteOwnIndexed(selfHandle, runtime, *arrayIndex))
      return true;

    // Cannot delete property (for example this may be a typed array).
    if (opFlags.getThrowOnError()) {
      // TODO: better error message.
      return runtime.raiseTypeError("Cannot delete property");
    }
    return false;
  }

  // slow path, check if object is lazy before continuing.
  if (LLVM_UNLIKELY(selfHandle->isLazy(runtime))) {
    // initialize and try again.
    initializeLazyObject(runtime, selfHandle);
    return deleteComputed(selfHandle, runtime, nameValHandle, opFlags);
  }

  // Convert the string to an SymbolID;
  LAZY_TO_IDENTIFIER(runtime, lv.key, lv.id);

  // Find the property by name.
  NamedPropertyDescriptor desc;
  auto pos = findProperty(selfHandle, runtime, *lv.id, desc);

  // If the property exists, make sure it is configurable.
  if (pos) {
    // If the property isn't configurable, fail.
    if (LLVM_UNLIKELY(!desc.flags.configurable)) {
      if (opFlags.getThrowOnError()) {
        // TODO: a better message.
        return runtime.raiseTypeError("Property is not configurable");
      }
      return false;
    }
  }

  // At this point we know that the named property either doesn't exist, or
  // is configurable and so can be deleted, or the object is a Proxy.

  // An index gets here if the object has "index-like" named properties besides
  // its indexed storage, so it is not an array. Delete the element with that
  // index too, or fail if it cannot be deleted.
  if (arrayIndex) {
    if (!deleteOwnIndexed(selfHandle, runtime, *arrayIndex)) {
      // Cannot delete property (for example this may be a typed array).
      if (opFlags.getThrowOnError()) {
        // TODO: better error message.
        return runtime.raiseTypeError("Cannot delete property");
      }
      return false;
    }
  }

  if (pos) {
    // delete the named property (if it exists).
    // Clear the deleted property value to prevent memory leaks.
    setNamedSlotValueUnsafe(
        *selfHandle, runtime, desc, SmallHermesValue::encodeEmptyValue());

    // Remove the property descriptor.
    JSObject::replaceClass(selfHandle, runtime, [&](Handle<HiddenClass> clazz) {
      return HiddenClass::deleteProperty(clazz, runtime, *pos);
    });
  } else if (LLVM_UNLIKELY(selfHandle->isProxyObject(runtime))) {
    CallResult<PseudoHandle<>> key = toPropertyKey(runtime, lv.key);
    if (key == ExecutionStatus::EXCEPTION)
      return ExecutionStatus::EXCEPTION;
    lv.key = std::move(*key);
    return proxyOpFlags(
        runtime,
        opFlags,
        "Proxy delete returned false",
        JSProxy::deleteComputed(selfHandle, runtime, lv.key));
  }

  return true;
}

CallResult<bool> JSObject::defineOwnPropertyInternal(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    DefinePropertyFlags dpFlags,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags) {
  assert(
      !opFlags.getMustExist() && "cannot use mustExist with defineOwnProperty");
  assert(
      !(dpFlags.setValue && dpFlags.isAccessor()) &&
      "Cannot set both value and accessor");
  assert(
      (dpFlags.setValue || dpFlags.isAccessor() ||
       valueOrAccessor.get().isUndefined()) &&
      "value must be undefined when all of setValue/setSetter/setGetter are "
      "false");
#ifndef NDEBUG
  if (dpFlags.isAccessor()) {
    assert(valueOrAccessor.get().isPointer() && "accessor must be non-empty");
    assert(
        !dpFlags.setWritable && !dpFlags.writable &&
        "writable must not be set with accessors");
  }
#endif

  // Is it an existing property.
  NamedPropertyDescriptor desc;
  auto pos = findProperty(selfHandle, runtime, name, desc);
  if (pos) {
    return updateOwnProperty(
        selfHandle,
        runtime,
        name,
        *pos,
        desc,
        dpFlags,
        valueOrAccessor,
        opFlags);
  }

  if (LLVM_UNLIKELY(selfHandle->getClass(runtime)->isSpecialInSearch())) {
    if (selfHandle->isProxyObject(runtime)) {
      struct : public Locals {
        PinnedValue<> nameVal;
      } lv;
      LocalsRAII lraii(runtime, &lv);
      if (name.isUniqued()) {
        lv.nameVal = HermesValue::encodeStringValue(
            runtime.getStringPrimFromSymbolID(name));
      } else {
        lv.nameVal = HermesValue::encodeSymbolValue(name);
      }
      return JSProxy::defineOwnProperty(
          selfHandle, runtime, lv.nameVal, dpFlags, valueOrAccessor, opFlags);
    }
    if (selfHandle->isLazy(runtime)) {
      // if the property was not found and the object is lazy we need to
      // initialize it and try again.
      JSObject::initializeLazyObject(runtime, selfHandle);
      return defineOwnPropertyInternal(
          selfHandle, runtime, name, dpFlags, valueOrAccessor, opFlags);
    }
    if (selfHandle->getClass(runtime)->isTypedArray() &&
        isNumericIndex(runtime, name)) {
      struct : public Locals {
        PinnedValue<> nameVal;
      } lv;
      LocalsRAII lraii(runtime, &lv);
      lv.nameVal = HermesValue::encodeStringValue(
          runtime.getStringPrimFromSymbolID(name));
      return refuseInvalidIndex(runtime, lv.nameVal, opFlags);
    }
    // Return here too, because if this path joined the other one, the class
    // flags would have to be loaded again after that.
    return addOwnProperty(
        selfHandle, runtime, name, dpFlags, valueOrAccessor, opFlags);
  }

  return addOwnProperty(
      selfHandle, runtime, name, dpFlags, valueOrAccessor, opFlags);
}

ExecutionStatus JSObject::defineNewOwnProperty(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropertyFlags propertyFlags,
    Handle<> valueOrAccessor) {
  assert(
      (!selfHandle->isProxyObject(runtime) || propertyFlags.privateName) &&
      "cannot define non-private properties on Proxy");
  assert(
      !(propertyFlags.accessor && !valueOrAccessor.get().isPointer()) &&
      "accessor must be non-empty");
  assert(
      !(propertyFlags.accessor && propertyFlags.writable) &&
      "writable must not be set with accessors");
  assert(
      !HiddenClass::debugIsPropertyDefined(
          selfHandle->getClass(runtime), runtime, name) &&
      "new property is already defined");
  // Ensure the object is non-lazy before adding the property.
  if (selfHandle->isLazy(runtime))
    initializeLazyObject(runtime, selfHandle);

  return addOwnPropertyImpl(
      selfHandle,
      runtime,
      name,
      propertyFlags,
      valueOrAccessor,
      /* runtimeModule */ nullptr,
      /* unit */ nullptr,
      /* cacheEntry */ nullptr);
}

/// Store the element \p index of the array \p selfHandle with
/// ArrayImpl::putOwnIndexedEntry(), which makes a dense array sparse. This is
/// out of line to keep it out of the way of the code for an array that stays
/// dense.
/// \return true, or an exception if there is no memory for the element.
LLVM_ATTRIBUTE_NOINLINE
static CallResult<bool> putSparseElement(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    uint32_t index,
    PropertyFlags flags,
    Handle<> valueOrAccessor) {
  if (LLVM_UNLIKELY(
          ArrayImpl::putOwnIndexedEntry(
              Handle<ArrayImpl>::vmcast(selfHandle),
              runtime,
              index,
              flags,
              valueOrAccessor) == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  return true;
}

CallResult<bool> JSObject::defineOwnComputedPrimitive(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    DefinePropertyFlags dpFlags,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags) {
  assert(
      !nameValHandle->isObject() &&
      "nameValHandle passed to "
      "defineOwnComputedPrimitive() cannot be "
      "an object");
  assert(
      !opFlags.getMustExist() && "cannot use mustExist with defineOwnProperty");
  assert(
      !(dpFlags.setValue && dpFlags.isAccessor()) &&
      "Cannot set both value and accessor");
  assert(
      (dpFlags.setValue || dpFlags.isAccessor() ||
       valueOrAccessor.get().isUndefined()) &&
      "value must be undefined when all of setValue/setSetter/setGetter are "
      "false");
  assert(
      !dpFlags.enableInternalSetter &&
      "Cannot set internalSetter on a computed property");
#ifndef NDEBUG
  if (dpFlags.isAccessor()) {
    assert(valueOrAccessor.get().isPointer() && "accessor must be non-empty");
    assert(
        !dpFlags.setWritable && !dpFlags.writable &&
        "writable must not be set with accessors");
  }
#endif

  struct : public Locals {
    PinnedValue<SymbolID> id;
    PinnedValue<> curValueOrAccessor;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // If the name is a valid integer array index, store it here.
  OptValue<uint32_t> arrayIndex;

  // If we have indexed storage, we must attempt to convert the name to array
  // index, even if the conversion is expensive.
  if (selfHandle->hasIndexedStorage(runtime)) {
    StringPrimitive *strPrim = nullptr;
    TO_ARRAY_INDEX(runtime, nameValHandle, strPrim, arrayIndex);
  }

  // If not storing a property with an array index name, or if we don't have
  // indexed storage, just pass to the named routine.
  if (!arrayIndex) {
    LAZY_TO_IDENTIFIER(runtime, nameValHandle, lv.id);
    return defineOwnPropertyInternal(
        selfHandle, runtime, *lv.id, dpFlags, valueOrAccessor, opFlags);
  }

  // At this point we know that we have indexed storage and that the property
  // has an index-like name.

  assert(
      !(opFlags.getInternalForce() && vmisa<ArrayImpl>(selfHandle.get())) &&
      "an element is not an internal property");

  // First check if a named property with the same name exists.
  if (selfHandle->getClass(runtime)->getHasIndexLikeProperties()) {
    LAZY_TO_IDENTIFIER(runtime, nameValHandle, lv.id);

    NamedPropertyDescriptor desc;
    auto pos = findProperty(selfHandle, runtime, *lv.id, desc);
    // If we found a named property, update it.
    if (pos) {
      return updateOwnProperty(
          selfHandle,
          runtime,
          *lv.id,
          *pos,
          desc,
          dpFlags,
          valueOrAccessor,
          opFlags);
    }
  }

  // Does an indexed property with that index exist?
  auto indexedPropPresent =
      getOwnIndexedPropertyFlags(selfHandle.get(), runtime, *arrayIndex);
  if (indexedPropPresent) {
    // The current value of the property.
    lv.curValueOrAccessor = LLVM_UNLIKELY(indexedPropPresent->accessor)
        ? getOwnIndexedAccessor(*selfHandle, runtime, *arrayIndex)
        : getOwnIndexed(selfHandle, runtime, *arrayIndex);

    auto updateStatus = checkPropertyUpdate(
        runtime,
        *indexedPropPresent,
        dpFlags,
        *lv.curValueOrAccessor,
        valueOrAccessor,
        opFlags);
    if (updateStatus == ExecutionStatus::EXCEPTION)
      return ExecutionStatus::EXCEPTION;
    if (updateStatus->first == PropertyUpdateStatus::failed)
      return false;

    // The property update is valid, but can the object hold the property with
    // the new flags? It can if they didn't change.
    if (updateStatus->second == *indexedPropPresent) {
      // If the value doesn't change, we are done.
      if (updateStatus->first == PropertyUpdateStatus::done)
        return true;

      // If we successfully updated the value, we are done.
      auto result =
          setOwnIndexed(selfHandle, runtime, *arrayIndex, valueOrAccessor);
      if (LLVM_UNLIKELY(result == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (*result)
        return true;

      // A sparse array refuses what an assignment cannot do: a new value for an
      // element that is not writable, and a new accessor. checkPropertyUpdate()
      // has allowed it, so the element is configurable. This does not share the
      // call below, because a dense array would then spill the new flags before
      // setOwnIndexed().
      if (selfHandle->getClass(runtime)->isSparseIndexed()) {
        assert(
            indexedPropPresent->configurable &&
            "the update of an element that is not configurable must fail");
        return putSparseElement(
            selfHandle,
            runtime,
            *arrayIndex,
            *indexedPropPresent,
            valueOrAccessor);
      }

      if (opFlags.getThrowOnError()) {
        // TODO: better error message.
        return runtime.raiseTypeError("cannot change read-only property value");
      }

      return false;
    }

    // The element of an array remains one, but only a sparse array can hold it
    // with these flags.
    if (vmisa<ArrayImpl>(selfHandle.get())) {
      // `done` means that only the flags change. Otherwise valueOrAccessor is
      // the new value, the new accessor, which checkPropertyUpdate() has merged
      // with the current one, or undefined, if an accessor becomes a data
      // element without a value.
      return putSparseElement(
          selfHandle,
          runtime,
          *arrayIndex,
          updateStatus->second,
          updateStatus->first == PropertyUpdateStatus::done
              ? Handle<>(lv.curValueOrAccessor)
              : valueOrAccessor);
    }

    // The elements of other objects have the flags that their kind gives them.
    if (opFlags.getThrowOnError()) {
      // TODO: better error message.
      return runtime.raiseTypeError("Cannot define property");
    }
    return false;
  }

  /// Can we add new properties?
  if (LLVM_UNLIKELY(selfHandle->getClass(runtime)->mayRefuseProperties())) {
    // A typed array has no other properties with an index than its elements.
    if (selfHandle->getClass(runtime)->isTypedArray())
      return refuseInvalidIndex(runtime, nameValHandle, opFlags);
    if (opFlags.getThrowOnError()) {
      return runtime.raiseTypeError(
          "cannot add a new property"); // TODO: better message.
    }
    return false;
  }

  // This is a new property with an index-like name.
  // The two stores that set result share the code after them, which keeps the
  // code for the other paths short.
  CallResult<bool> result{false};
  auto arrayHandle = Handle<JSArray>::dyn_vmcast(selfHandle);
  if (arrayHandle &&
      LLVM_UNLIKELY(*arrayIndex >= JSArray::getLength(*arrayHandle, runtime))) {
    // We need to update the array's ".length" property too.
    if (LLVM_UNLIKELY(!isLengthWritable(arrayHandle, runtime))) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "Cannot assign to read-only 'length' property of array");
      }
      return false;
    }
    result = JSArray::putNewElementAndLength(
        arrayHandle,
        runtime,
        *arrayIndex,
        newElementFlags(dpFlags),
        valueOrAccessor);
  } else if (canNewPropertyBeIndexed(dpFlags)) {
    result = setOwnIndexed(
        selfHandle,
        runtime,
        *arrayIndex,
        dpFlags.setValue ? valueOrAccessor : Runtime::getUndefinedValue());
  } else if (vmisa<ArrayImpl>(selfHandle.get())) {
    // Only a sparse array can hold an element with these flags.
    return putSparseElement(
        selfHandle,
        runtime,
        *arrayIndex,
        newElementFlags(dpFlags),
        valueOrAccessor);
  } else {
    // We are adding a new named property with an index-like name to a String
    // object.
    LAZY_TO_IDENTIFIER(runtime, nameValHandle, lv.id);
    return addOwnProperty(
        selfHandle, runtime, *lv.id, dpFlags, valueOrAccessor, opFlags);
  }

  if (LLVM_UNLIKELY(result == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  if (!*result) {
    if (opFlags.getThrowOnError()) {
      // TODO: better error message.
      return runtime.raiseTypeError("Cannot define property");
    }
    return false;
  }
  return true;
}

CallResult<bool> JSObject::defineOwnComputed(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<> nameValHandle,
    DefinePropertyFlags dpFlags,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags) {
  struct : public Locals {
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  auto converted = toPropertyKeyIfObject(runtime, nameValHandle);
  if (LLVM_UNLIKELY(converted == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  lv.key = std::move(*converted);
  return defineOwnComputedPrimitive(
      selfHandle, runtime, lv.key, dpFlags, valueOrAccessor, opFlags);
}

CallResult<HermesValue> JSObject::getPrivateField(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<SymbolID> privateName,
    PrivateNameCacheEntry *cacheEntry) {
  NamedPropertyDescriptor desc;
  // 1. Let entry be PrivateElementFind(O, P).
  auto pos = findProperty(selfHandle, runtime, *privateName, desc);
  // 2. If entry is empty, throw a TypeError exception.
  if (!pos.hasValue()) {
    return runtime.raiseTypeErrorForValue(
        privateName, "Private property does not exist: ");
  }
  // This must be a private field since methods and accessors are not stored
  // directly in the instance. So just directly return it.
  if (cacheEntry && !selfHandle->getClass(runtime)->isDictionaryNoCache()) {
    cacheEntry->clazz = selfHandle->getClassGCPtr();
    cacheEntry->slot = desc.slot;
    cacheEntry->nameVal = *privateName;
  }
  return getNamedSlotValueUnsafe(*selfHandle, runtime, desc).unboxToHV(runtime);
}

ExecutionStatus JSObject::setPrivateField(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    Handle<SymbolID> privateName,
    Handle<> valueHandle,
    PrivateNameCacheEntry *cacheEntry) {
  NamedPropertyDescriptor desc;
  // 1. Let entry be PrivateElementFind(O, P).
  auto pos = findProperty(selfHandle, runtime, *privateName, desc);
  // 2. If entry is empty, throw a TypeError exception.
  if (!pos.hasValue()) {
    return runtime.raiseTypeErrorForValue(
        privateName, "Private property does not exist: ");
  }
  // This must be a private field since methods and accessors are not stored
  // directly in the instance. So just directly set it.
  if (cacheEntry && !selfHandle->getClass(runtime)->isDictionaryNoCache()) {
    cacheEntry->clazz = selfHandle->getClassGCPtr();
    cacheEntry->slot = desc.slot;
    cacheEntry->nameVal = static_cast<RootSymbolID>(*privateName);
  }
  auto shv = SmallHermesValue::encodeHermesValue(*valueHandle, runtime);
  setNamedSlotValueUnsafe(*selfHandle, runtime, desc, shv);
  return ExecutionStatus::RETURNED;
}

std::string JSObject::getNameIfExists(PointerBase &base) {
  // Try "displayName" first, if it is defined.
  if (auto nameVal = tryGetNamedNoAlloc(
          this, base, Predefined::getSymbolID(Predefined::displayName))) {
    if (auto *name = dyn_vmcast<StringPrimitive>(nameVal->unboxToHV(base))) {
      return converter(name);
    }
  }
  // A native function that is still lazy has no "name" property yet, and
  // defining it here would allocate. It keeps the name in the cell until
  // then.
  if (auto *nativeFun = dyn_vmcast<NativeFunction>(this)) {
    if (nativeFun->isLazy(base))
      return getRuntime(&base).convertSymbolToUTF8(nativeFun->getLazyName());
  }
  // Next, use "name" if it is defined.
  if (auto nameVal = tryGetNamedNoAlloc(
          this, base, Predefined::getSymbolID(Predefined::name))) {
    if (auto *name = dyn_vmcast<StringPrimitive>(nameVal->unboxToHV(base))) {
      return converter(name);
    }
  }
  // There is no other way to access the "name" property on an object.
  return "";
}

#ifdef HERMES_MEMORY_INSTRUMENTATION
std::string JSObject::getHeuristicTypeName(GC &gc) {
  PointerBase &base = gc.getPointerBase();
  if (auto constructorVal = tryGetNamedNoAlloc(
          this, base, Predefined::getSymbolID(Predefined::constructor))) {
    if (auto *constructor = dyn_vmcast<JSObject>(
            constructorVal->unboxToHV(gc.getPointerBase()))) {
      auto name = constructor->getNameIfExists(base);
      // If the constructor's name doesn't exist, or it is just the object
      // constructor, attempt to find a different name.
      if (!name.empty() && name != "Object")
        return name;
    }
  }

  std::string name = getVT()->snapshotMetaData.defaultNameForNode(this);
  // A constructor's name was not found, check if the object is in dictionary
  // mode.
  if (getClass(base)->isDictionary()) {
    return name + "(Dictionary)";
  }

  // If it's not an Object, the CellKind is most likely good enough on its own
  if (getKind() != CellKind::JSObjectKind) {
    return name;
  }

  // If the object isn't a dictionary, and it has only a few property names,
  // make the name based on those property names.
  std::vector<std::string> propertyNames;
  HiddenClass::forEachPropertyNoAlloc(
      getClass(base),
      base,
      [&gc, &propertyNames](SymbolID id, NamedPropertyDescriptor) {
        if (InternalProperty::isInternal(id)) {
          // Internal properties aren't user-visible, skip them.
          return;
        }
        propertyNames.emplace_back(gc.convertSymbolToUTF8(id));
      });
  // NOTE: One option is to sort the property names before truncation, to
  // reduce the number of groups; however, by not sorting them it makes it
  // easier to spot sets of objects with the same properties but in different
  // orders, and thus find HiddenClass optimizations to make.

  // For objects with a lot of properties but aren't in dictionary mode yet,
  // keep the number displayed small.
  constexpr int kMaxPropertiesForTypeName = 5;
  bool truncated = false;
  if (propertyNames.size() > kMaxPropertiesForTypeName) {
    propertyNames.erase(
        propertyNames.begin() + kMaxPropertiesForTypeName, propertyNames.end());
    truncated = true;
  }
  // The final name should look like Object(a, b, c).
  if (propertyNames.empty()) {
    // Don't add parentheses for objects with no properties.
    return name;
  }
  name += "(";
  bool first = true;
  for (const auto &prop : propertyNames) {
    if (!first) {
      name += ", ";
    }
    first = false;
    name += prop;
  }
  if (truncated) {
    // No need to check for comma edge case because this only happens for
    // greater than one property.
    static_assert(
        kMaxPropertiesForTypeName >= 1,
        "Property truncation should not happen for 0 properties");
    name += ", ...";
  }
  name += ")";
  return name;
}

std::string JSObject::_snapshotNameImpl(GCCell *cell, GC &gc) {
  auto *const self = vmcast<JSObject>(cell);
  return self->getHeuristicTypeName(gc);
}

void JSObject::_snapshotAddEdgesImpl(GCCell *cell, GC &gc, HeapSnapshot &snap) {
  auto *const self = vmcast<JSObject>(cell);

  // Add the prototype as a property edge, so it's easy for JS developers to
  // walk the prototype chain on their own.
  if (self->getParentGCPtr(gc.getPointerBase())) {
    snap.addNamedEdge(
        HeapSnapshot::EdgeType::Property,
        // __proto__ chosen for similarity to V8.
        "__proto__",
        gc.getObjectID(self->getParent(gc.getPointerBase())));
  }

  HiddenClass::forEachPropertyNoAlloc(
      self->getClass(gc.getPointerBase()),
      gc.getPointerBase(),
      [self, &gc, &snap](SymbolID id, NamedPropertyDescriptor desc) {
        if (InternalProperty::isInternal(id)) {
          // Internal properties aren't user-visible, skip them.
          return;
        }
        // Else, it's a user-visible property.
        HermesValue prop =
            getNamedSlotValueUnsafe(self, gc.getPointerBase(), desc.slot)
                .toHV(gc.getPointerBase());
        const llvh::Optional<HeapSnapshot::NodeID> idForProp =
            gc.getSnapshotID(prop);
        if (!idForProp) {
          return;
        }
        std::string propName = gc.convertSymbolToUTF8(id);
        // If the property name is a valid array index, display it as an
        // "element" instead of a "property". This will put square brackets
        // around the number and sort it numerically rather than
        // alphabetically. A not-uniqued name is never an index: for a Symbol,
        // the text is only its description.
        if (auto index = id.isUniqued() ? ::hermes::toArrayIndex(propName)
                                        : llvh::None) {
          snap.addIndexedEdge(
              HeapSnapshot::EdgeType::Element,
              index.getValue(),
              idForProp.getValue());
        } else {
          snap.addNamedEdge(
              HeapSnapshot::EdgeType::Property, propName, idForProp.getValue());
        }
      });
}

void JSObject::_snapshotAddLocationsImpl(
    GCCell *cell,
    GC &gc,
    HeapSnapshot &snap) {
  auto *const self = vmcast<JSObject>(cell);
  PointerBase &base = gc.getPointerBase();
  // Add the location of the constructor function for this object, if that
  // constructor is a user-defined JS function.
  if (auto constructorVal = tryGetNamedNoAlloc(
          self, base, Predefined::getSymbolID(Predefined::constructor))) {
    if (constructorVal->isObject()) {
      if (auto *constructor =
              dyn_vmcast<JSFunction>(constructorVal->getObject(base))) {
        constructor->addLocationToSnapshot(snap, gc.getObjectID(self), gc);
      }
    }
  }
}
#endif

std::pair<uint32_t, uint32_t> JSObject::_getOwnIndexedRangeImpl(
    JSObject *self,
    PointerBase &) {
  return {0, 0};
}

bool JSObject::_haveOwnIndexedImpl(JSObject *self, Runtime &, uint32_t) {
  return false;
}

OptValue<PropertyFlags> JSObject::_getOwnIndexedPropertyFlagsImpl(
    JSObject *self,
    Runtime &runtime,
    uint32_t) {
  return llvh::None;
}

HermesValue
JSObject::_getOwnIndexedImpl(PseudoHandle<JSObject>, Runtime &, uint32_t) {
  return HermesValue::encodeEmptyValue();
}

CallResult<bool>
JSObject::_setOwnIndexedImpl(Handle<JSObject>, Runtime &, uint32_t, Handle<>) {
  return false;
}

bool JSObject::_deleteOwnIndexedImpl(Handle<JSObject>, Runtime &, uint32_t) {
  return false;
}

bool JSObject::_checkAllOwnIndexedImpl(
    JSObject * /*self*/,
    Runtime & /*runtime*/,
    ObjectVTable::CheckAllOwnIndexedMode /*mode*/) {
  return true;
}

HermesValue JSObject::_jitCallImpl(Runtime *runtime, JSObject *self) {
  {
    struct : Locals {
      PinnedValue<JSObject> target;
    } lv;
    LocalsRAII lraii{*runtime, &lv};
    lv.target = self;
    // Throw an exception because this object is not callable.
    (void)runtime->raiseTypeErrorForValue(lv.target, " is not a function");
  }
  _sh_throw_current(runtime);
}

void JSObject::preventExtensionsNonProxy(
    Handle<JSObject> self,
    Runtime &runtime) {
  assert(
      !self->isProxyObject(runtime) &&
      "[[Extensible]] slot cannot be set directly on Proxy objects");
  // Lazy objects must be materialized before their class flags change,
  // because materialization replaces the class.
  if (LLVM_UNLIKELY(self->isLazy(runtime)))
    initializeLazyObject(runtime, self);
  // Don't update the class, which invalidates caches, if nothing changes.
  if (!self->isExtensible(runtime))
    return;
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.clazz = self->getClass(runtime);
  HiddenClass *newClazz = HiddenClass::markNoExtend(lv.clazz, runtime);
  self->updateClass(runtime, newClazz);
}

CallResult<bool> JSObject::preventExtensions(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    PropOpFlags opFlags) {
  if (LLVM_UNLIKELY(selfHandle->isProxyObject(runtime))) {
    return JSProxy::preventExtensions(selfHandle, runtime, opFlags);
  }
  JSObject::preventExtensionsNonProxy(selfHandle, runtime);
  return true;
}

/// SetIntegrityLevel (ES2026 7.3.15) for a Proxy, whose own properties are
/// only reachable through its traps. \p frozen selects "frozen" over
/// "sealed".
static ExecutionStatus setProxyIntegrityLevel(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    bool frozen) {
  CallResult<bool> statusRes = JSProxy::preventExtensions(
      selfHandle, runtime, PropOpFlags().plusThrowOnError());
  if (LLVM_UNLIKELY(statusRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  assert(*statusRes && "preventExtensions with ThrowOnError returned false");

  struct : public Locals {
    PinnedValue<JSArray> keys;
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  CallResult<PseudoHandle<JSArray>> keysRes = JSObject::getOwnPropertyKeys(
      selfHandle,
      runtime,
      OwnKeysFlags()
          .plusIncludeSymbols()
          .plusIncludeNonSymbols()
          .plusIncludeNonEnumerable());
  if (LLVM_UNLIKELY(keysRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  lv.keys = std::move(*keysRes);
  for (uint32_t i = 0, len = JSArray::getLength(*lv.keys, runtime); i < len;
       ++i) {
    lv.key = lv.keys->at(runtime, i).unboxToHV(runtime);
    // Index keys may come back as numbers, but the traps must see strings.
    if (lv.key->isNumber()) {
      CallResult<PseudoHandle<StringPrimitive>> strRes =
          toString_RJS(runtime, lv.key);
      if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      lv.key = HermesValue::encodeStringValue(strRes->get());
    }
    DefinePropertyFlags dpFlags{};
    dpFlags.setConfigurable = 1;
    dpFlags.configurable = 0;
    if (frozen) {
      ComputedPropertyDescriptor desc;
      CallResult<bool> descRes =
          JSObject::getOwnComputedDescriptor(selfHandle, runtime, lv.key, desc);
      if (LLVM_UNLIKELY(descRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      if (!*descRes)
        continue;
      if (!desc.flags.accessor) {
        dpFlags.setWritable = 1;
        dpFlags.writable = 0;
      }
    }
    CallResult<bool> defRes = JSObject::defineOwnComputed(
        selfHandle,
        runtime,
        lv.key,
        dpFlags,
        Runtime::getUndefinedValue(),
        PropOpFlags().plusThrowOnError());
    if (LLVM_UNLIKELY(defRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }
  return ExecutionStatus::RETURNED;
}

/// TestIntegrityLevel (ES2026 7.3.16) for a Proxy, whose own properties are
/// only reachable through its traps. \p frozen selects "frozen" over
/// "sealed".
static CallResult<bool> testProxyIntegrityLevel(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    bool frozen) {
  CallResult<bool> extensibleRes = JSProxy::isExtensible(selfHandle, runtime);
  if (LLVM_UNLIKELY(extensibleRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  if (*extensibleRes)
    return false;

  struct : public Locals {
    PinnedValue<JSArray> keys;
    PinnedValue<> key;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  CallResult<PseudoHandle<JSArray>> keysRes = JSObject::getOwnPropertyKeys(
      selfHandle,
      runtime,
      OwnKeysFlags()
          .plusIncludeSymbols()
          .plusIncludeNonSymbols()
          .plusIncludeNonEnumerable());
  if (LLVM_UNLIKELY(keysRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;
  lv.keys = std::move(*keysRes);
  for (uint32_t i = 0, len = JSArray::getLength(*lv.keys, runtime); i < len;
       ++i) {
    lv.key = lv.keys->at(runtime, i).unboxToHV(runtime);
    // Index keys may come back as numbers, but the traps must see strings.
    if (lv.key->isNumber()) {
      CallResult<PseudoHandle<StringPrimitive>> strRes =
          toString_RJS(runtime, lv.key);
      if (LLVM_UNLIKELY(strRes == ExecutionStatus::EXCEPTION))
        return ExecutionStatus::EXCEPTION;
      lv.key = HermesValue::encodeStringValue(strRes->get());
    }
    ComputedPropertyDescriptor desc;
    CallResult<bool> descRes =
        JSObject::getOwnComputedDescriptor(selfHandle, runtime, lv.key, desc);
    if (LLVM_UNLIKELY(descRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    if (!*descRes)
      continue;
    if (desc.flags.configurable)
      return false;
    if (frozen && !desc.flags.accessor && desc.flags.writable)
      return false;
  }
  return true;
}

/// \return true if \p self is a TypedArray with elements. A TypedArray's
/// [[DefineOwnProperty]] rejects making an element non-configurable
/// or non-writable, so SetIntegrityLevel cannot succeed on such an object.
static bool isTypedArrayWithElements(JSObject *self, Runtime &runtime) {
  auto *ta = dyn_vmcast<JSTypedArrayBase>(self);
  return ta && ta->attached(runtime) && ta->getLength() != 0;
}

ExecutionStatus JSObject::seal(Handle<JSObject> selfHandle, Runtime &runtime) {
  if (LLVM_UNLIKELY(isTypedArrayWithElements(*selfHandle, runtime))) {
    preventExtensionsNonProxy(selfHandle, runtime);
    return runtime.raiseTypeError("Cannot seal a TypedArray with elements");
  }
  if (LLVM_UNLIKELY(selfHandle->isProxyObject(runtime)))
    return setProxyIntegrityLevel(selfHandle, runtime, false);

  if (LLVM_UNLIKELY(selfHandle->isLazy(runtime)))
    initializeLazyObject(runtime, selfHandle);

  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.clazz = selfHandle->getClass(runtime);

  // Already sealed?
  if (lv.clazz->isSealed())
    return ExecutionStatus::RETURNED;

  lv.clazz = HiddenClass::seal(lv.clazz, runtime);
  selfHandle->updateClass(runtime, *lv.clazz);

  return ExecutionStatus::RETURNED;
}

ExecutionStatus JSObject::freeze(
    Handle<JSObject> selfHandle,
    Runtime &runtime) {
  if (LLVM_UNLIKELY(isTypedArrayWithElements(*selfHandle, runtime))) {
    preventExtensionsNonProxy(selfHandle, runtime);
    return runtime.raiseTypeError("Cannot freeze a TypedArray with elements");
  }
  if (LLVM_UNLIKELY(selfHandle->isProxyObject(runtime)))
    return setProxyIntegrityLevel(selfHandle, runtime, true);

  if (LLVM_UNLIKELY(selfHandle->isLazy(runtime)))
    initializeLazyObject(runtime, selfHandle);

  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.clazz = selfHandle->getClass(runtime);

  // Already frozen?
  if (lv.clazz->isFrozen())
    return ExecutionStatus::RETURNED;

  lv.clazz = HiddenClass::freeze(lv.clazz, runtime);
  selfHandle->updateClass(runtime, *lv.clazz);

  return ExecutionStatus::RETURNED;
}

void JSObject::updatePropertyFlagsWithoutTransitions(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    PropertyFlags flagsToClear,
    PropertyFlags flagsToSet,
    OptValue<llvh::ArrayRef<SymbolID>> props) {
  JSObject::replaceClass(selfHandle, runtime, [&](Handle<HiddenClass> clazz) {
    return HiddenClass::updatePropertyFlagsWithoutTransitions(
        clazz, runtime, flagsToClear, flagsToSet, props);
  });
}

CallResult<bool> JSObject::isExtensible(
    PseudoHandle<JSObject> self,
    Runtime &runtime) {
  if (LLVM_UNLIKELY(self->isProxyObject(runtime))) {
    struct : public Locals {
      PinnedValue<JSObject> self;
    } lv;
    LocalsRAII lraii(runtime, &lv);
    lv.self = std::move(self);
    return JSProxy::isExtensible(lv.self, runtime);
  }
  return self->isExtensible(runtime);
}

CallResult<bool> JSObject::isSealed(
    PseudoHandle<JSObject> self,
    Runtime &runtime) {
  if (LLVM_UNLIKELY(self->isProxyObject(runtime))) {
    struct : public Locals {
      PinnedValue<JSObject> self;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.self = std::move(self);
    return testProxyIntegrityLevel(lv.self, runtime, false);
  }
  if (self->getClass(runtime)->isSealed())
    return true;
  if (self->getClass(runtime)->isExtensible())
    return false;

  struct : public Locals {
    PinnedValue<JSObject> self;
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.self = std::move(self);
  lv.clazz = lv.self->getClass(runtime);

  if (!HiddenClass::areAllNonConfigurable(lv.clazz, runtime)) {
    return false;
  }

  if (!checkAllOwnIndexed(
          *lv.self,
          runtime,
          ObjectVTable::CheckAllOwnIndexedMode::NonConfigurable)) {
    return false;
  }

  lv.clazz = HiddenClass::markAsSealed(lv.clazz, runtime);
  lv.self->updateClass(runtime, *lv.clazz);

  return true;
}

CallResult<bool> JSObject::isFrozen(
    PseudoHandle<JSObject> self,
    Runtime &runtime) {
  if (LLVM_UNLIKELY(self->isProxyObject(runtime))) {
    struct : public Locals {
      PinnedValue<JSObject> self;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.self = std::move(self);
    return testProxyIntegrityLevel(lv.self, runtime, true);
  }
  if (self->getClass(runtime)->isFrozen())
    return true;
  if (self->getClass(runtime)->isExtensible())
    return false;

  struct : public Locals {
    PinnedValue<JSObject> self;
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.self = std::move(self);
  lv.clazz = lv.self->getClass(runtime);

  if (!HiddenClass::areAllReadOnly(lv.clazz, runtime)) {
    return false;
  }

  if (!checkAllOwnIndexed(
          *lv.self, runtime, ObjectVTable::CheckAllOwnIndexedMode::ReadOnly)) {
    return false;
  }

  lv.clazz = HiddenClass::markAsFrozen(lv.clazz, runtime);
  lv.self->updateClass(runtime, *lv.clazz);

  return true;
}

void JSObject::setCachedUsingEpoch(Handle<JSObject> self, Runtime &runtime) {
  // Typed objects never change class or parent, so they never need to bump the
  // epoch, and their shared class cannot change flags.
  if (self->getClass(runtime)->isTyped())
    return;
  // Lazy objects must be materialized before their class flags change,
  // because materialization replaces the class.
  if (LLVM_UNLIKELY(self->isLazy(runtime)))
    initializeLazyObject(runtime, self);
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.clazz = self->getClass(runtime);
  HiddenClass *newClazz =
      HiddenClass::markAsCachedUsingEpoch(lv.clazz, runtime);
  // Ensure that the epoch doesn't get incremented during this operation
  // We're just flipping the flag on the HiddenClass, so it's safe to bypass the
  // increment in this case.
  self->updateClassIgnoringEpochUnsafe(runtime, newClazz);
}

void JSObject::setWatchedByRuntime(Handle<JSObject> self, Runtime &runtime) {
  // Typed objects never change.
  if (self->getClass(runtime)->getWatchedByRuntime() ||
      self->getClass(runtime)->isTyped())
    return;
  setCachedUsingEpoch(self, runtime);
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.clazz = self->getClass(runtime);
  HiddenClass *newClazz =
      HiddenClass::markAsWatchedByRuntime(lv.clazz, runtime);
  // This only sets a flag, like in setCachedUsingEpoch().
  self->updateClassIgnoringEpochUnsafe(runtime, newClazz);
}

CallResult<bool> JSObject::addOwnProperty(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    DefinePropertyFlags dpFlags,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags,
    RuntimeModule *runtimeModule,
    SHUnit *unit,
    WritePropertyCacheEntry *cacheEntry) {
  /// Can we add more properties?
  if (!selfHandle->isExtensible(runtime) && !opFlags.getInternalForce()) {
    if (opFlags.getThrowOnError()) {
      return raiseErrorForSymbolName(
          runtime, false, "Cannot add new property '", name, "'");
    }
    return false;
  }

  // JSObject::newPropertyFlags has a copy of this conversion. Calling it here
  // changes the code generated for this function. Keep the two the same.
  PropertyFlags flags{};

  // Accessors don't set writeable.
  if (dpFlags.isAccessor()) {
    dpFlags.setWritable = 0;
    flags.accessor = 1;
  }

  // Override the default flags if specified.
  if (dpFlags.setEnumerable)
    flags.enumerable = dpFlags.enumerable;
  if (dpFlags.setWritable)
    flags.writable = dpFlags.writable;
  if (dpFlags.setConfigurable)
    flags.configurable = dpFlags.configurable;
  flags.internalSetter = dpFlags.enableInternalSetter;

  if (LLVM_UNLIKELY(
          addOwnPropertyImpl(
              selfHandle,
              runtime,
              name,
              flags,
              valueOrAccessor,
              runtimeModule,
              unit,
              cacheEntry) == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  return true;
}

void JSObject::tryCacheAddProperty(
    Handle<JSObject> self,
    Runtime &runtime,
    RuntimeModule *runtimeModule,
    SHUnit *unit,
    WritePropertyCacheEntry *writeCacheEntry,
    Handle<HiddenClass> startClazz,
    SlotIndex slot,
    Handle<HiddenClass> resultClazz) {
  assert(
      !startClazz->isSingleOwner() &&
      "an add to a single-owner class can never be hit again");
  assert(writeCacheEntry && !resultClazz->isDictionary());
  assert(*startClazz != *resultClazz && "must be a transition");
  assert(
      ((unit != nullptr) ^ (runtimeModule != nullptr)) &&
      "unable to determine where to allocate AddPropertyCacheEntry");

  // We know the slot fits because the result HC isn't a dictionary.
  static_assert(
      HiddenClass::kDictionaryThreshold < WritePropertyCacheEntry::kMaxSlot);
  assert(slot <= WritePropertyCacheEntry::kMaxSlot);

  {
    NoAllocScope noAlloc{runtime};

    // If any parents are dictionaries, they won't have their HiddenClass change
    // when properties are modified. Parent cache epoch is incremented when the
    // HiddenClass changes, so we can't cache this add.
    // Proxies and HostObjects are excluded for the same reason: what they hold
    // is not described by their HiddenClass, so the epoch cannot track them. A
    // Proxy also cannot be traversed with getParent() at all, since its
    // prototype is given by its target and traps.
    // Perform these checks up here to avoid allocating an unused add cache
    // entry if they fail.
    if (!parentsAllowEpochCaching(*self, runtime))
      return;

    uint32_t parentCacheEpoch = runtime.getParentCacheEpoch();
    uint32_t addCacheIndex = writeCacheEntry->getAddCacheIndex();
    if (addCacheIndex == 0) {
      // Need to allocate a new AddPropertyCacheEntry in the RuntimeModule.
      if (auto optIdx = runtimeModule
              ? runtimeModule->allocateAddCacheEntry()
              : sh_unit_allocate_add_cache_entry(unit)) {
        addCacheIndex = *optIdx;
        writeCacheEntry->setAddCacheIndex(addCacheIndex);
      } else {
        // Might fail if we're out of bits to use for the index.
        return;
      }
    }

    assert(
        writeCacheEntry->getAddCacheIndex() == addCacheIndex &&
        addCacheIndex != 0);

    // Populate AddPropertyCacheEntry.
    AddPropertyCacheEntry &addCacheEntry = runtimeModule
        ? runtimeModule->getAddCacheEntry(addCacheIndex)
        : sh_unit_get_add_cache_entry(unit, addCacheIndex);
    addCacheEntry.setParentEpochAndSlot(parentCacheEpoch, slot);
    addCacheEntry.startClazz =
        CompressedPointer::encodeNonNull(*startClazz, runtime);
    addCacheEntry.resultClazz =
        CompressedPointer::encodeNonNull(*resultClazz, runtime);
    addCacheEntry.parent = self->getParentGCPtr(runtime);
  }

  markParentsCachedUsingEpoch(self, runtime);
}

bool JSObject::parentsAllowEpochCaching(JSObject *self, PointerBase &base) {
  for (JSObject *cur = self->getParent(base); cur != nullptr;
       cur = cur->getParent(base)) {
    if (LLVM_UNLIKELY(cur->isProxyObject(base) || cur->isHostObject(base)))
      return false;
    if (cur->getClass(base)->isDictionary())
      return false;
  }
  return true;
}

/// \return true if setCachedUsingEpoch would leave \p obj unchanged: it is
/// marked already, or it is typed, which setCachedUsingEpoch skips.
static bool isEpochMarkNoop(JSObject *obj, PointerBase &base) {
  return obj->isCachedUsingEpoch(base) || obj->getClass(base)->isTyped();
}

void JSObject::markParentsCachedUsingEpoch(
    Handle<JSObject> self,
    Runtime &runtime) {
  // An earlier fill has usually marked the whole chain already, so return
  // without rooting anything if marking would change no object.
  // A marked object is never lazy, since setCachedUsingEpoch materializes
  // before marking, so skipping one never skips a materialization.
  {
    NoAllocScope noAlloc{runtime};
    JSObject *cur = self->getParent(runtime);
    while (cur && isEpochMarkNoop(cur, runtime))
      cur = cur->getParent(runtime);
    if (!cur)
      return;
  }

  struct : public Locals {
    PinnedValue<JSObject> cur;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  // Mark everything along the prototype chain as a cached parent.
  for (lv.cur = self->getParent(runtime); lv.cur.get() != nullptr;
       lv.cur = lv.cur->getParent(runtime)) {
    if (!isEpochMarkNoop(lv.cur.get(), runtime))
      JSObject::setCachedUsingEpoch(lv.cur, runtime);
  }
}

void JSObject::tryCacheComputedAdd(
    Handle<JSObject> self,
    Runtime &runtime,
    SymbolID name,
    Handle<HiddenClass> startClazz,
    SlotIndex slot,
    Handle<HiddenClass> resultClazz) {
  // The slot of a class that is not a dictionary fits in an entry.
  static_assert(
      HiddenClass::kDictionaryThreshold <= ComputedPropertyCache::kMaxSlot,
      "a slot of a cacheable class must fit in an entry");
  {
    NoAllocScope noAlloc{runtime};
    HiddenClass *start = *startClazz;
    HiddenClass *result = *resultClazz;
    assert(
        !start->isSingleOwner() &&
        "an add to a single-owner class can never be hit again");
    assert(start != result && "must be a transition");
    // A start class that is not extensible cannot have reached the add
    // without InternalForce, which no computed put passes; the entry must
    // not depend on that.
    if (!start->isExtensible() || !ComputedPropertyCache::isCacheable(start) ||
        !ComputedPropertyCache::isCacheable(result) ||
        !parentsAllowEpochCaching(*self, runtime))
      return;
    assert(
        slot == start->getNumProperties() &&
        "the added property must take the next slot");
    assert(
        result->getNumProperties() == slot + 1 &&
        "an add must give the result one more property");
    assert(
        HiddenClass::debugIsPropertyDefined(result, runtime, name) &&
        "the result class must have the added name");
    assert(
        !HiddenClass::debugIsPropertyDefined(start, runtime, name) &&
        "the start class must not have the added name");
    runtime.getComputedPropertyCache().insertAdd(
        runtime, start, name, result, slot, runtime.getFullParentCacheEpoch());
  }

  // Like tryCacheAddProperty: any change to an object on the chain must now
  // bump the epoch. This allocates only after the entry is written.
  markParentsCachedUsingEpoch(self, runtime);
}

ExecutionStatus JSObject::addOwnPropertyImpl(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    PropertyFlags propertyFlags,
    Handle<> valueOrAccessor,
    RuntimeModule *runtimeModule,
    SHUnit *unit,
    WritePropertyCacheEntry *cacheEntry,
    bool cacheComputedAdd) {
  assert(
      (propertyFlags.privateName || !selfHandle->isProxyObject(runtime)) &&
      "Internal non-private properties cannot be added to Proxy objects");
  assert(
      !(cacheEntry && cacheComputedAdd) &&
      "an add is cached by at most one cache");
  assert(
      !(vmisa<ArrayImpl>(selfHandle.get()) &&
        runtime.getIdentifierTable().symbolToArrayIndex(name)) &&
      "an element must not be a named property");

  struct : public Locals {
    PinnedValue<HiddenClass> startClazz;
    PinnedValue<HiddenClass> resultClazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  // Add a new property to the class.
  // TODO: if we check for OOM here in the future, we must undo the slot
  // allocation.
  lv.startClazz = selfHandle->getClass(runtime);
  auto addResult = HiddenClass::addProperty(
      lv.startClazz,
      runtime,
      name,
      propertyFlags,
      MutableHandle<HiddenClass>(lv.resultClazz));
  if (LLVM_UNLIKELY(addResult == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  SlotIndex slot = *addResult;
  selfHandle->updateClass(runtime, *lv.resultClazz);

  if (LLVM_UNLIKELY(
          allocateNewSlotStorage(selfHandle, runtime, slot, valueOrAccessor) ==
          ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  // Every change to a single-owner class replaces it, so nothing can hit an
  // add recorded with one as the start class.
  if (cacheEntry && !lv.resultClazz->isDictionary() &&
      !lv.startClazz->isSingleOwner()) {
    tryCacheAddProperty(
        selfHandle,
        runtime,
        runtimeModule,
        unit,
        cacheEntry,
        lv.startClazz,
        slot,
        lv.resultClazz);
  } else if (
      cacheComputedAdd && !lv.resultClazz->isDictionary() &&
      !lv.startClazz->isSingleOwner()) {
    tryCacheComputedAdd(
        selfHandle, runtime, name, lv.startClazz, slot, lv.resultClazz);
  }

  return ExecutionStatus::RETURNED;
}

void JSObject::addNewOwnPropertyInSlot(
    JSObject *self,
    Runtime &runtime,
    HiddenClass *clazz,
    SlotIndex slot,
    SmallHermesValue value) {
  assert(self && clazz && "must have a HiddenClass to transition to");
  self->updateClass(runtime, clazz);

  if (slot < JSObject::DIRECT_PROPERTY_SLOTS) {
    NoAllocScope noAlloc{runtime};
    JSObject::setNamedSlotValueDirectUnsafe(self, runtime, slot, value);
    return;
  }

  uint32_t indirectSlot = slot - JSObject::DIRECT_PROPERTY_SLOTS;

  if (LLVM_LIKELY(self->propStorage_)) {
    NoAllocScope noAlloc{runtime};
    PropStorage *storage = self->propStorage_.getNonNull(runtime);
    // The storage can be longer than the class needs: JSObject::create with
    // a propertyCount sizes it for that count (JSON.parse counts duplicate
    // keys). The slot then already exists; store in place, as
    // allocateNewSlotStorage does.
    if (LLVM_UNLIKELY(indirectSlot < storage->size())) {
      storage->set(indirectSlot, value, runtime.getHeap());
      return;
    }
    assert(
        indirectSlot == storage->size() && "must be adding the next property");
    if (LLVM_LIKELY(indirectSlot < storage->capacity())) {
      storage->pushWithinCapacity(runtime, value);
      return;
    }
  }

  // Slow path, must allocate.
  struct : public Locals {
    PinnedValue<JSObject> self;
    PinnedValue<> value;
    PinnedValue<PropStorage> storage;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.self = self;
  lv.value = value.unboxToHV(runtime);

  // Load and modify storage, then store it back into self.
  if (!lv.self->propStorage_) {
    assert(indirectSlot == 0 && "allocated slot must be at end");
    auto arrRes = runtime.ignoreAllocationFailure(
        PropStorage::create(runtime, DEFAULT_PROPERTY_CAPACITY));
    lv.storage.castAndSetHermesValue<PropStorage>(arrRes);
    // It's likely that the capacity will be enough to use pushWithinCapacity,
    // but encoding the value back into SHV may allocate and trim the storage.
    // Avoid problems by using push_back.
    lv.storage->push_back(lv.storage, runtime, lv.value);
  } else {
    lv.storage = lv.self->propStorage_.getNonNull(runtime);
    // We know that the capacity is already not high enough due to above checks,
    // so don't do the check twice. Just call the slow path.
    PropStorage::pushBackSlowPath(lv.storage, runtime, lv.value);
  }

  lv.self->propStorage_.setNonNull(runtime, *lv.storage, runtime.getHeap());
}

CallResult<bool> JSObject::updateOwnProperty(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    HiddenClass::PropertyPos propertyPos,
    NamedPropertyDescriptor desc,
    const DefinePropertyFlags dpFlags,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags) {
  // A new value for an array's `length` is converted before it is validated.
  if (LLVM_UNLIKELY(desc.flags.internalSetter) && dpFlags.setValue) {
    assert(
        vmisa<JSArray>(selfHandle.get()) &&
        name == Predefined::getSymbolID(Predefined::length) &&
        "only an array's length has an internal setter");
    return arraySetLength(
        Handle<JSArray>::vmcast(selfHandle),
        runtime,
        propertyPos,
        desc,
        dpFlags,
        valueOrAccessor,
        opFlags);
  }

  auto updateStatus = checkPropertyUpdate(
      runtime,
      desc.flags,
      dpFlags,
      getNamedSlotValueUnsafe(selfHandle.get(), runtime, desc)
          .unboxToHV(runtime),
      valueOrAccessor,
      opFlags);
  if (updateStatus == ExecutionStatus::EXCEPTION)
    return ExecutionStatus::EXCEPTION;
  if (updateStatus->first == PropertyUpdateStatus::failed)
    return false;

  // If the property flags changed, update them.
  if (updateStatus->second != desc.flags) {
    desc.flags = updateStatus->second;
    JSObject::replaceClass(selfHandle, runtime, [&](Handle<HiddenClass> clazz) {
      return HiddenClass::updateProperty(
          clazz, runtime, propertyPos, desc.flags);
    });
  }

  if (updateStatus->first == PropertyUpdateStatus::done)
    return true;
  assert(
      updateStatus->first == PropertyUpdateStatus::needSet &&
      "unexpected PropertyUpdateStatus");

  // checkPropertyUpdate() can return needSet without a value or accessor, to
  // clear the value. valueOrAccessor is undefined then.
  assert(
      (dpFlags.setValue || dpFlags.isAccessor() ||
       valueOrAccessor->isUndefined()) &&
      "the value must be undefined if there is none");
  auto shv = SmallHermesValue::encodeHermesValue(*valueOrAccessor, runtime);
  setNamedSlotValueUnsafe(selfHandle.get(), runtime, desc, shv);
  // Storing a new accessor does not change the class. With unchanged
  // flags nothing has bumped the epoch; after a flags change,
  // replaceClass above already has, and this second bump is harmless.
  // Caches that depend on the accessors of an epoch-cached object
  // (intrinsicGetterGroupValid) must see the change.
  if (dpFlags.isAccessor() &&
      LLVM_UNLIKELY(selfHandle->isCachedUsingEpoch(runtime)))
    runtime.incParentCacheEpoch();

  return true;
}

CallResult<bool> JSObject::arraySetLength(
    Handle<JSArray> selfHandle,
    Runtime &runtime,
    HiddenClass::PropertyPos pos,
    NamedPropertyDescriptor desc,
    DefinePropertyFlags dpFlags,
    Handle<> value,
    PropOpFlags opFlags) {
  assert(dpFlags.setValue && "the descriptor must have a [[Value]]");
  assert(!opFlags.getInternalForce() && "length is not an internal property");

  uint32_t newLength;
  if (LLVM_UNLIKELY(
          !value->isNumber() ||
          !JSArray::numberToArrayLength(value->getNumber(), newLength))) {
    auto lengthRes = JSArray::toArrayLength(runtime, value);
    if (LLVM_UNLIKELY(lengthRes == ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
    newLength = *lengthRes;
    // The conversion may have run JS, which can change `length`, or allocated,
    // which can drop the property map that pos refers to. So look `length` up
    // again.
    auto newPos = findProperty(
        selfHandle, runtime, Predefined::getSymbolID(Predefined::length), desc);
    assert(newPos && "an array always has a length");
    pos = *newPos;
  }

  assert(
      !desc.flags.enumerable && !desc.flags.configurable &&
      !desc.flags.accessor && "unexpected flags of an array's length");
  const PropertyFlags values = givenAttributeValues(dpFlags);

  // `length` is neither enumerable nor configurable, and that cannot change.
  // While it is writable, any other update is valid.
  if (LLVM_LIKELY(
          desc.flags.writable && !values.enumerable && !values.configurable)) {
    if (dpFlags.setWritable && !dpFlags.writable) {
      desc.flags.writable = 0;
      JSObject::replaceClass(
          selfHandle, runtime, [&](Handle<HiddenClass> clazz) {
            return HiddenClass::updateProperty(clazz, runtime, pos, desc.flags);
          });
    }
    return JSArray::setLength(selfHandle, runtime, newLength, opFlags);
  }

  // Otherwise the update is valid only if it does not change anything.
  if (values.enumerable || values.configurable || values.writable) {
    if (opFlags.getThrowOnError())
      return runtime.raiseTypeError("property is not configurable");
    return false;
  }
  if (newLength != JSArray::getLength(*selfHandle, runtime)) {
    if (opFlags.getThrowOnError())
      return runtime.raiseTypeError("property is not writable");
    return false;
  }
  return true;
}

CallResult<std::pair<JSObject::PropertyUpdateStatus, PropertyFlags>>
JSObject::checkPropertyUpdate(
    Runtime &runtime,
    const PropertyFlags currentFlags,
    DefinePropertyFlags dpFlags,
    const HermesValue curValueOrAccessor,
    Handle<> valueOrAccessor,
    PropOpFlags opFlags) {
  // 8.12.9 [5] Return true, if every field in Desc is absent.
  if (dpFlags.isEmpty())
    return std::make_pair(PropertyUpdateStatus::done, currentFlags);

  assert(
      (!dpFlags.isAccessor() || (!dpFlags.setWritable && !dpFlags.writable)) &&
      "can't set both accessor and writable");
  assert(
      !dpFlags.enableInternalSetter &&
      "cannot change the value of internalSetter");

  const PropertyFlags given = givenAttributes(dpFlags);
  const PropertyFlags values = givenAttributeValues(dpFlags);
  // The given attributes that differ from the current ones.
  PropertyFlags changed{};
  changed._flags = (currentFlags._flags ^ values._flags) & given._flags;

  // 8.12.9 [6] Return true, if every field in Desc also occurs in current and
  // the value of every field in Desc is the same value as the corresponding
  // field in current when compared using the SameValue algorithm (9.12).
  if (LLVM_LIKELY(!changed._flags)) {
    if (!dpFlags.isAccessor()) {
      // Equal bits are always the same value, so the call is not needed then.
      if (LLVM_LIKELY(!currentFlags.accessor) &&
          (!dpFlags.setValue ||
           curValueOrAccessor.getRaw() == valueOrAccessor->getRaw() ||
           isSameValue(curValueOrAccessor, *valueOrAccessor))) {
        return std::make_pair(PropertyUpdateStatus::done, currentFlags);
      }
    } else if (currentFlags.accessor) {
      auto *curAccessor = vmcast<PropertyAccessor>(curValueOrAccessor);
      auto *newAccessor = vmcast<PropertyAccessor>(valueOrAccessor.get());

      if ((!dpFlags.setGetter || curAccessor->getter == newAccessor->getter) &&
          (!dpFlags.setSetter || curAccessor->setter == newAccessor->setter)) {
        return std::make_pair(PropertyUpdateStatus::done, currentFlags);
      }
    }
  }

  // The InternalForce() flag indicate the property update should go through, no
  // matter what. This is used by internal properties, which are often
  // implementation details and not real JS properties.
  if (opFlags.getInternalForce()) {
    return std::make_pair(PropertyUpdateStatus::needSet, currentFlags);
  }

  // 8.12.9 [7]
  // If the property is not configurable, some aspects are not changeable.
  if (!currentFlags.configurable) {
    // Trying to change non-configurable to configurable?
    if (dpFlags.configurable) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "property is not configurable"); // TODO: better message.
      }
      return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
    }

    // Trying to change the enumerability of non-configurable property?
    if (changed.enumerable) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "property is not configurable"); // TODO: better message.
      }
      return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
    }
  }

  PropertyFlags newFlags = currentFlags;

  // 8.12.9 [8] If IsGenericDescriptor(Desc) is true, then no further validation
  // is required.
  if (!(dpFlags.setValue || dpFlags.setWritable || dpFlags.setGetter ||
        dpFlags.setSetter)) {
    // Do nothing
  }
  // 8.12.9 [9]
  // Changing between accessor and data descriptor?
  else if (currentFlags.accessor != dpFlags.isAccessor()) {
    if (!currentFlags.configurable) {
      if (opFlags.getThrowOnError()) {
        return runtime.raiseTypeError(
            "property is not configurable"); // TODO: better message.
      }
      return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
    }

    // If we change from accessor to data descriptor, Preserve the existing
    // values of the converted property’s [[Configurable]] and [[Enumerable]]
    // attributes and set the rest of the property’s attributes to their default
    // values.
    // If it's the other way around, since the accessor doesn't have the
    // [[Writable]] attribute, do nothing.
    newFlags.writable = 0;

    // If we are changing from accessor to non-accessor, we must set a new
    // value.
    if (!dpFlags.isAccessor())
      dpFlags.setValue = 1;
  }
  // 8.12.9 [10] if both are data descriptors.
  else if (!currentFlags.accessor) {
    if (!currentFlags.configurable) {
      if (!currentFlags.writable) {
        // If the current property is not writable, but the new one is.
        if (dpFlags.writable) {
          if (opFlags.getThrowOnError()) {
            return runtime.raiseTypeError(
                "property is not configurable"); // TODO: better message.
          }
          return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
        }

        // If we are setting a different value. No attribute changes here, so
        // [6] has returned if the value is the same.
        if (dpFlags.setValue) {
          if (opFlags.getThrowOnError()) {
            return runtime.raiseTypeError(
                "property is not writable"); // TODO: better message.
          }
          return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
        }
      }
    }
  }
  // 8.12.9 [11] Both are accessors.
  else {
    auto *curAccessor = vmcast<PropertyAccessor>(curValueOrAccessor);
    auto *newAccessor = vmcast<PropertyAccessor>(valueOrAccessor.get());

    // If not configurable, make sure that nothing is changing.
    if (!currentFlags.configurable) {
      if ((dpFlags.setGetter && newAccessor->getter != curAccessor->getter) ||
          (dpFlags.setSetter && newAccessor->setter != curAccessor->setter)) {
        if (opFlags.getThrowOnError()) {
          return runtime.raiseTypeError(
              "property is not configurable"); // TODO: better message.
        }
        return std::make_pair(PropertyUpdateStatus::failed, PropertyFlags{});
      }
    }

    // If not setting the getter or the setter, re-use the current one.
    if (!dpFlags.setGetter)
      newAccessor->getter.set(runtime, curAccessor->getter, runtime.getHeap());
    if (!dpFlags.setSetter)
      newAccessor->setter.set(runtime, curAccessor->setter, runtime.getHeap());
  }

  // 8.12.9 [12] For each attribute field of Desc that is present, set the
  // correspondingly named attribute of the property named P of object O to the
  // value of the field.
  newFlags.changeFlags(given, values);

  if (dpFlags.setValue)
    newFlags.accessor = false;
  else if (dpFlags.isAccessor())
    newFlags.accessor = true;
  else
    return std::make_pair(PropertyUpdateStatus::done, newFlags);

  return std::make_pair(PropertyUpdateStatus::needSet, newFlags);
}

CallResult<bool> JSObject::internalSetter(
    Handle<JSObject> selfHandle,
    Runtime &runtime,
    SymbolID name,
    NamedPropertyDescriptor /*desc*/,
    Handle<> value,
    PropOpFlags opFlags) {
  if (vmisa<JSArray>(selfHandle.get())) {
    if (name == Predefined::getSymbolID(Predefined::length)) {
      return JSArray::setLength(
          Handle<JSArray>::vmcast(selfHandle), runtime, value, opFlags);
    }
  }

  llvm_unreachable("unhandled property in Object::internalSetter()");
}

namespace {

/// Helper function to add all the property names of an object to an
/// array, starting at the given index.
/// All string keys are added as Symbols, to aid lookup in GetNextPName.
/// All number keys are added as numbers.
/// Only enumerable properties are included.
/// Write the number of object properties for the obj to index 1 of \p arr
/// (does not include proto properties).
/// Returns the index after the last property added.
CallResult<uint32_t> appendAllPropertyKeys(
    Handle<JSObject> obj,
    Runtime &runtime,
    MutableHandle<ArrayStorageSmall> arr,
    uint32_t beginIndex,
    OwnKeysFlags okFlags) {
  struct : public Locals {
    PinnedValue<> prop;
    PinnedValue<StringPrimitive> tmpString;
    PinnedValue<SymbolID> propId;
    PinnedValue<JSObject> head;
    PinnedValue<JSArray> enumerableProps;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  uint32_t size = beginIndex;
  // We know that duplicate property names can only exist between objects in
  // the prototype chain. Hence there should not be duplicated properties
  // before we start to look at any prototype.
  bool needDedup = false;
  lv.head = obj;

  // Make sure we can store SymbolID::RawType in DenseSet.
  assert(
      llvh::DenseMapInfo<SymbolID::RawType>::getEmptyKey() >=
          SymbolID::FIRST_INVALID_ID &&
      "can't store SymbolID::RawType in DenseSet");
  assert(
      llvh::DenseMapInfo<SymbolID::RawType>::getTombstoneKey() >=
          SymbolID::FIRST_INVALID_ID &&
      "can't store SymbolID::RawType in DenseSet");

  // Keep track of the unique props we have seen so far. The props may be
  // strings (SymbolIDs) or index names.
  llvh::SmallDenseSet<SymbolID::RawType, 8> dedupNames;
  // Store uint64_t in the set here to avoid collisions between tombstone/empty
  // keys and real indices.
  // In reality, all inserted keys will be valid array indices, meaning they
  // will fit in 32 bits.
  llvh::SmallDenseSet<uint64_t, 8> dedupIdxNames;
  // Add the current value of prop and/or propIdHandle to correct set(s).
  // Always called after property is added to \c arr, so the symbols in
  // dedupNames stay alive.
  auto addToDedup = [&lv, &dedupIdxNames, &dedupNames, &runtime](
                        Handle<> prop, Handle<SymbolID> propIdHandle) {
    if (prop->isNumber()) {
      assert(
          doubleToArrayIndex(prop->getNumber()) &&
          "getOwnPropertyKeys should only return numbers for indices");
      uint32_t d = prop->getNumberAs<uint32_t>();
      dedupIdxNames.insert(d);
    } else {
      SymbolID sym = propIdHandle.get();
      dedupNames.insert(sym.unsafeGetRaw());
      // We need to make sure that we check for duplicates across the number and
      // string types. This is because 3 should be treated as a duplicate of
      // '3'. Therefore, we attempt to convert this string to a number, and
      // insert the resulting value in the duplicate set.
      lv.tmpString = runtime.getStringPrimFromSymbolID(*propIdHandle);
      OptValue<uint32_t> strToIdx = toArrayIndex(*lv.tmpString);
      if (LLVM_UNLIKELY(strToIdx)) {
        dedupIdxNames.insert(*strToIdx);
      }
    }
  }; // end of lambda expression
  for (bool first = true; lv.head.get(); first = false) {
    // enumerableProps will contain all enumerable own properties from obj.
    // Impl note: this is the only place where getOwnPropertyKeys will be
    // called without IncludeNonEnumerable on a Proxy.  Everywhere else,
    // trap ordering is specified but ES9 13.7.5.15 says "The mechanics and
    // order of enumerating the properties is not specified", which is
    // unusual.
    auto cr = JSObject::getOwnPropertyKeys(lv.head, runtime, okFlags);
    if (LLVM_UNLIKELY(cr == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    lv.enumerableProps = std::move(*cr);
    if (first && beginIndex > 0) {
      auto endIndex = SmallHermesValue::encodeNumberValue(
          lv.enumerableProps->getEndIndex(), runtime);
      arr->set(1, endIndex, runtime.getHeap());
    }
    for (unsigned i = 0, e = lv.enumerableProps->getEndIndex(); i < e; ++i) {
      lv.prop = lv.enumerableProps->at(runtime, i).unboxToHV(runtime);
      assert(
          (lv.prop->isNumber() || lv.prop->isString() || lv.prop->isSymbol()) &&
          "property name is not a string or number");
      if (lv.prop->isSymbol()) {
        lv.propId = lv.prop->getSymbol();
      } else if (lv.prop->isString()) {
        if (LLVM_UNLIKELY(
                runtime.getIdentifierTable().getSymbolFromPrimitive(
                    runtime,
                    createPseudoHandle(lv.prop->getString()),
                    lv.propId) == ExecutionStatus::EXCEPTION)) {
          return ExecutionStatus::EXCEPTION;
        }
      }
      if (!needDedup) {
        // If no dedup is needed, add it directly.
        if (LLVM_UNLIKELY(
                ArrayStorageSmall::push_back(arr, runtime, lv.prop) ==
                ExecutionStatus::EXCEPTION)) {
          return ExecutionStatus::EXCEPTION;
        }
        addToDedup(lv.prop, lv.propId);
        ++size;
        continue;
      }
      // Otherwise check the existing sets for matches.
      bool dupFound;
      if (lv.prop->isNumber()) {
        dupFound = dedupIdxNames.count(lv.prop->getNumber());
      } else {
        assert(
            (lv.prop->isString() || lv.prop->isSymbol()) &&
            "getOwnPropertyKeys only returns symbol, string, or number");
        dupFound = dedupNames.count(lv.propId.get().unsafeGetRaw());

        lv.tmpString = lv.prop->isString()
            ? lv.prop->getString()
            : runtime.getStringPrimFromSymbolID(*lv.propId);

        // If we still haven't found a duplicate and there have been previous
        // index names, then attempt to convert this string prop to an index and
        // check that number value for duplicates.
        if (LLVM_UNLIKELY(!dupFound && !dedupIdxNames.empty())) {
          OptValue<uint32_t> propNum = toArrayIndex(*lv.tmpString);
          if (LLVM_UNLIKELY(propNum))
            dupFound = dedupIdxNames.count(*propNum);
        }
      }
      if (LLVM_LIKELY(!dupFound)) {
        if (LLVM_UNLIKELY(
                ArrayStorageSmall::push_back(arr, runtime, lv.prop) ==
                ExecutionStatus::EXCEPTION)) {
          return ExecutionStatus::EXCEPTION;
        }
        addToDedup(lv.prop, lv.propId);
        ++size;
      }
    }
    // Continue to follow the prototype chain.
    CallResult<PseudoHandle<JSObject>> parentRes =
        JSObject::getPrototypeOf(createPseudoHandle(*lv.head), runtime);
    if (LLVM_UNLIKELY(parentRes == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    lv.head = parentRes->get();
    needDedup = true;
  }
  return size;
}

/// Does not allocate.
/// \pre \p obj is suitable for caching.
/// \return the capacity that setProtoClasses() needs for \p obj.
uint32_t protoClassesSize(Runtime &runtime, JSObject *obj) {
  // The end index, the number of own properties and the null at the end.
  uint32_t size = 3;
  // setProtoClasses() stops at an unsuitable object too. If that is a Proxy,
  // getParent() must not be called.
  do {
    ++size;
    obj = obj->getParent(runtime);
  } while (obj && obj->shouldCacheForIn(runtime));
  return size;
}

/// Adds the hidden classes of the prototype chain of obj to arr,
/// starting with the class of obj at index 2, etc., and
/// terminates with null.
/// Index 0 will contain the end index after this is complete.
/// Index 1 will contain the number of properties pushed in obj.
/// Index 2 will contain the class of obj.
///
/// \param obj The object whose prototype chain should be output
/// \param[out] arr The array where the classes will be appended. This
/// array is cleared if any object is unsuitable for caching.
ExecutionStatus setProtoClasses(
    Runtime &runtime,
    Handle<JSObject> obj,
    MutableHandle<ArrayStorageSmall> arr) {
  // Layout of a JSArray stored in the for-in cache:
  // [numProtos, numObjProps, class(obj),
  // class(proto(obj)), class(proto(proto(obj))), ..., null,
  // prop0, prop1, ...]
  // prop0 is at index numProtos.
  // There are numObjProps properties on obj before the proto properties start.

  struct : public Locals {
    PinnedValue<JSObject> head;
    PinnedValue<> clazz;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.head = *obj;
  MutableHandle<JSObject> head{lv.head};
  // Push entries 0 and 1 (we'll fill them in later).
  lv.clazz = HermesValue::encodeTrustedNumberValue(0);
  if (LLVM_UNLIKELY(
          ArrayStorageSmall::push_back(arr, runtime, lv.clazz) ==
          ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  if (LLVM_UNLIKELY(
          ArrayStorageSmall::push_back(arr, runtime, lv.clazz) ==
          ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  while (head.get()) {
    if (!head->shouldCacheForIn(runtime)) {
      arr->clear(runtime);
      return ExecutionStatus::RETURNED;
    }
    if (head->isLazy(runtime)) {
      // Ensure all properties have been initialized before caching the hidden
      // class. Not doing this will result in changes to the hidden class
      // when getOwnPropertyKeys is called later.
      JSObject::initializeLazyObject(runtime, head);
    }
    lv.clazz = HermesValue::encodeObjectValue(head->getClass(runtime));
    if (LLVM_UNLIKELY(
            ArrayStorageSmall::push_back(arr, runtime, lv.clazz) ==
            ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    head = head->getParent(runtime);
  }
  lv.clazz = HermesValue::encodeNullValue();
  if (LLVM_UNLIKELY(
          ArrayStorageSmall::push_back(arr, runtime, lv.clazz) ==
          ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }

  auto endIndex = SmallHermesValue::encodeNumberValue(arr->size(), runtime);
  arr->set(0, endIndex, runtime.getHeap());
  return ExecutionStatus::RETURNED;
}

/// Verifies that the classes of obj's prototype chain still matches those
/// previously prefixed to arr by setProtoClasses.
/// Assumes that the first elements are the count of HiddenClasses and the count
/// of the object's own properties, and element 2 is is the object's own
/// HiddenClass, so it doesn't check those.
/// Does not allocate.
///
/// \param obj The object whose prototype chain should be verified
/// \param arr Array previously populated by setProtoClasses
/// \return The index after the terminating null if everything matches,
/// otherwise 0.
uint32_t
matchesProtoClasses(Runtime &runtime, JSObject *obj, ArrayStorageSmall *arr) {
  JSObject *head = obj->getParent(runtime);
  // Skip the counts and object's own class.
  uint32_t i = 3;
  while (head) {
    auto protoCls = arr->at(i++);
    if (protoCls.isNull() || protoCls.getObject() != head->getClassGCPtr() ||
        head->isProxyObject(runtime)) {
      return 0;
    }
    head = head->getParent(runtime);
  }
  // The chains must both end at the same point.
  if (head || !arr->at(i++).isNull()) {
    return 0;
  }
  assert(i > 0 && "success should be positive");
  return i;
}

/// The slow case of getForInPropertyNames(): build the array of properties, and
/// cache it if possible. Not inlined, to keep the fast case small.
/// \pre The class of \p obj has no for-in cache.
LLVM_ATTRIBUTE_NOINLINE
CallResult<PseudoHandle<ArrayStorageSmall>> buildForInPropertyNames(
    Runtime &runtime,
    Handle<JSObject> obj,
    uint32_t &beginIndex,
    uint32_t &endIndex) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
    PinnedValue<ArrayStorageSmall> arr;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  lv.clazz = obj->getClass(runtime);

  auto ownPropEstimate = lv.clazz->getNumProperties();
  const bool objCanCache = obj->shouldCacheForIn(runtime);
  uint32_t capacity = ownPropEstimate;
  if (objCanCache)
    capacity += protoClassesSize(runtime, *obj);
  // Allocate in the young generation, although a cached array lives long. An
  // allocation in the old generation takes the GC lock, so it may have to wait
  // for a background collection, also when the array is not cached in the end.
  auto arrRes = ArrayStorageSmall::create(runtime, capacity);
  if (LLVM_UNLIKELY(arrRes == ExecutionStatus::EXCEPTION)) {
    return ExecutionStatus::EXCEPTION;
  }
  lv.arr.castAndSetHermesValue<ArrayStorageSmall>(*arrRes);
  if (objCanCache &&
      setProtoClasses(runtime, obj, lv.arr) == ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  beginIndex = lv.arr->size();
  // If obj or any of its prototypes are unsuitable for caching, then
  // beginIndex is 0 and we return an array with only the property names.
  bool canCache = beginIndex;
  auto end = appendAllPropertyKeys(
      obj,
      runtime,
      lv.arr,
      beginIndex,
      OwnKeysFlags().plusIncludeNonSymbols().plusKeepSymbols());
  if (end == ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  endIndex = *end;
  // Avoid degenerate memory explosion: if > 75% of the array is properties
  // or classes from prototypes, then don't cache it.
  const bool tooMuchProto = *end / 4 > ownPropEstimate;
  if (canCache && !tooMuchProto) {
    assert(beginIndex > 0 && "cached array must start with proto classes");
#ifdef HERMES_SLOW_DEBUG
    assert(
        beginIndex == matchesProtoClasses(runtime, *obj, *lv.arr) && "matches");
#endif
    lv.clazz->setForInCache(*lv.arr, runtime);
  }
  return createPseudoHandle(*lv.arr);
}

} // namespace

CallResult<PseudoHandle<ArrayStorageSmall>> getForInPropertyNames(
    Runtime &runtime,
    Handle<JSObject> obj,
    uint32_t &beginIndex,
    uint32_t &endIndex) {
  // Fast case: Check the cache. Nothing here allocates.
  if (obj->shouldCacheForIn(runtime)) {
    HiddenClass *clazz = obj->getClass(runtime);
    if (ArrayStorageSmall *arr = clazz->getForInCache(runtime)) {
      beginIndex = matchesProtoClasses(runtime, *obj, arr);
      if (beginIndex) {
        // Cache is valid for this object, so use it.
        endIndex = arr->size();
        return createPseudoHandle(arr);
      }
      // Invalid for this object. We choose to clear the cache since the
      // changes to the prototype chain probably affect other objects too.
      clazz->clearForInCache(runtime);
    }
  }
  return buildForInPropertyNames(runtime, obj, beginIndex, endIndex);
}

CallResult<PseudoHandle<>> getIndexedWithReceiver_RJS(
    Runtime &runtime,
    Handle<JSObject> srcHandle,
    uint64_t index,
    Handle<> receiver) {
  JSObject *src = *srcHandle;
  if (auto *arr = dyn_vmcast<ArrayImpl>(src)) {
    const SmallHermesValue elem = arr->getOwnDataElement64(runtime, index);
    if (LLVM_LIKELY(!elem.isEmpty()))
      return createPseudoHandle(elem.unboxToHV(runtime));
    if (LLVM_LIKELY(index < 0xFFFF'FFFFu)) {
      PinnedValue<> key = PinnedHermesValue::encodeTrustedNumberValue(index);
      return JSObject::getIndexWithoutValue_RJS(
          srcHandle, runtime, key, receiver);
    }
  } else if (
      auto optRes = tryFastGetComputedNotArrayMayAlloc(runtime, src, index)) {
    return createPseudoHandle(*optRes);
  }

  PinnedValue<> hvIndex = PinnedHermesValue::encodeTrustedNumberValue(index);
  // TODO: call a less general function?
  return JSObject::getComputedWithReceiver_RJS(
      srcHandle, runtime, hvIndex, receiver);
}

} // namespace vm
} // namespace hermes
