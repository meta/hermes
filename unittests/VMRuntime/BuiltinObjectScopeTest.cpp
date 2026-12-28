/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/BuiltinObjectScope.h"

#include "hermes/VM/Callable.h"
#include "hermes/VM/ComputedPropertyCache-inline.h"
#include "hermes/VM/DictPropertyMap.h"
#include "hermes/VM/HiddenClass.h"
#include "hermes/VM/JSObject.h"
#include "hermes/VM/PrimitiveBox.h"
#include "hermes/VM/PropertyAccessor.h"

#include "VMRuntimeTestHelpers.h"

#include "gtest/gtest.h"

#include <string>
#include <vector>

using namespace hermes::vm;

namespace {

/// The number of property slots inside an object.
constexpr unsigned D = JSObject::DIRECT_PROPERTY_SLOTS;

/// The runtime configuration of these tests: the usual test heap, with the
/// Handle-SAN trees moving the heap on every allocation instead of one in a
/// hundred.
const RuntimeConfig kScopeTestRTConfig =
    RuntimeConfig::Builder()
        .withGCConfig(
            GCConfig::Builder(kTestGCConfigBuilder)
                .withSanitizeConfig(
                    GCSanitizeConfig::Builder().withSanitizeRate(1.0).build())
                .build())
        .build();

/// The fixture of every BuiltinObjectScope test.
class BuiltinObjectScopeTest : public RuntimeTestFixtureBase {
 public:
  /// Create the runtime with kScopeTestRTConfig.
  BuiltinObjectScopeTest() : RuntimeTestFixtureBase(kScopeTestRTConfig) {}
};

/// Write the symbol \p name to \p out. \return the symbol, which stays alive
/// while \p out holds it.
SymbolID
sym(Runtime &runtime, const std::string &name, MutableHandle<SymbolID> out) {
  auto res = getSymbolHandleForTest(runtime, createASCIIRef(name.c_str()), out);
  EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  return *out;
}

/// \return the name of the numbered property \p i, "p<i>".
std::string numbered(unsigned i) {
  return "p" + std::to_string(i);
}

/// Add the property \p name with the number \p value and the flags \p flags
/// to \p obj, which must not have it.
void add(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name,
    double value,
    PropertyFlags flags = PropertyFlags::defaultNewNamedPropertyFlags()) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  lv.value = HermesValue::encodeTrustedNumberValue(value);
  EXPECT_EQ(
      ExecutionStatus::RETURNED,
      JSObject::defineNewOwnProperty(obj, runtime, *lv.name, flags, lv.value));
}

/// Add the properties p<begin>..p<end-1> to \p obj, each holding its number.
void addNumbered(
    Runtime &runtime,
    Handle<JSObject> obj,
    unsigned begin,
    unsigned end) {
  for (unsigned i = begin; i < end; ++i)
    add(runtime, obj, numbered(i), i);
}

/// Delete the property \p name of \p obj.
void del(Runtime &runtime, Handle<JSObject> obj, const std::string &name) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  auto res = JSObject::deleteNamed(obj, runtime, *lv.name);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_TRUE(*res);
}

/// Make the existing property \p name of \p obj non-writable.
void makeReadOnly(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  DefinePropertyFlags dpf{};
  dpf.setWritable = 1;
  dpf.writable = 0;
  auto res = JSObject::defineOwnProperty(
      obj, runtime, *lv.name, dpf, Runtime::getUndefinedValue());
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_TRUE(*res);
}

/// \return the descriptor of the own property \p name of \p obj, or None if
/// it doesn't exist.
llvh::Optional<NamedPropertyDescriptor>
find(Runtime &runtime, Handle<JSObject> obj, const std::string &name) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  NamedPropertyDescriptor desc;
  if (!JSObject::getOwnNamedDescriptor(obj, runtime, *lv.name, desc))
    return llvh::None;
  return desc;
}

/// Expect \p obj to have an own property \p name holding the number
/// \p value.
void expectValue(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name,
    double value) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  EXPECT_TRUE(find(runtime, obj, name).hasValue()) << name;
  sym(runtime, name, lv.name);
  auto res = JSObject::getNamed_RJS(obj, runtime, *lv.name);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  ASSERT_TRUE((*res)->isNumber()) << name;
  EXPECT_EQ(value, (*res)->getNumber()) << name;
}

/// Expect \p obj to have an own property \p name in the slot \p slot.
void expectSlot(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name,
    SlotIndex slot) {
  auto desc = find(runtime, obj, name);
  ASSERT_TRUE(desc.hasValue()) << name;
  EXPECT_EQ(slot, desc->slot) << name;
}

/// Expect the own named properties of \p obj to be \p names, in that order.
void expectKeys(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::vector<std::string> &names) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.clazz = obj->getClass(runtime);
  std::vector<SymbolID> actual;
  HiddenClass::forEachProperty(
      lv.clazz, runtime, [&actual](SymbolID id, NamedPropertyDescriptor) {
        actual.push_back(id);
      });
  ASSERT_EQ(names.size(), actual.size());
  for (size_t i = 0; i < names.size(); ++i)
    EXPECT_EQ(sym(runtime, names[i], lv.name), actual[i]) << names[i];
}

/// Add the property \p name, which \p obj must not have, with the value
/// \p value and the flags \p dpf to \p obj, which must be in a scope, through
/// JSObject::addBuiltinProperty.
void addDirect(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name,
    Handle<> value,
    DefinePropertyFlags dpf = DefinePropertyFlags::getNewNonEnumerableFlags()) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  JSObject::addBuiltinProperty(
      obj, runtime, *lv.name, JSObject::newPropertyFlags(dpf), value);
}

/// Add the property \p name, which \p obj must not have, with the value
/// \p value and the flags \p dpf to \p obj through
/// JSObject::defineOwnProperty.
void addGeneral(
    Runtime &runtime,
    Handle<JSObject> obj,
    const std::string &name,
    Handle<> value,
    DefinePropertyFlags dpf = DefinePropertyFlags::getNewNonEnumerableFlags()) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  sym(runtime, name, lv.name);
  auto res = JSObject::defineOwnProperty(obj, runtime, *lv.name, dpf, value);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_TRUE(*res);
}

/// Add the properties p<begin>..p<end-1> to \p obj, each holding its number,
/// with addDirect.
void addNumberedDirect(
    Runtime &runtime,
    Handle<JSObject> obj,
    unsigned begin,
    unsigned end) {
  struct : public Locals {
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  for (unsigned i = begin; i < end; ++i) {
    lv.value = HermesValue::encodeTrustedNumberValue(i);
    addDirect(runtime, obj, numbered(i), lv.value);
  }
}

/// \return the content of the slot of the own property \p name of \p obj: for
/// an accessor, the PropertyAccessor.
HermesValue
slotValue(Runtime &runtime, Handle<JSObject> obj, const std::string &name) {
  auto desc = find(runtime, obj, name);
  EXPECT_TRUE(desc.hasValue()) << name;
  if (!desc)
    return HermesValue::encodeEmptyValue();
  return JSObject::getNamedSlotValueUnsafe(*obj, runtime, *desc)
      .unboxToHV(runtime);
}

/// Make \p out an ordinary object without properties, and publish its class
/// by opening and closing an empty scope on it.
void makeSingleOwnerObject(Runtime &runtime, MutableHandle<JSObject> out) {
  out = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{runtime, out, 0};
  }
  EXPECT_TRUE(out->getClass(runtime)->isSingleOwner());
}

/// A native function that does nothing. \return undefined.
CallResult<HermesValue> doNothing(void *, Runtime &) {
  return HermesValue::encodeUndefinedValue();
}

/// Opening a scope gives the object a map and a storage sized for the total,
/// keeps its properties and leaves the class it had to its other objects.
/// Fails if the scope steals the shared map, renumbers slots, sizes the map
/// or the storage from anything but the total, or creates the storage at its
/// final size.
TEST_F(BuiltinObjectScopeTest, OpenKeepsProperties) {
  struct : public Locals {
    PinnedValue<JSObject> first;
    PinnedValue<JSObject> second;
    PinnedValue<HiddenClass> shared;
    PinnedValue<DictPropertyMap> map;
    PinnedValue<PropStorage> storage;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  PropertyFlags readOnly = PropertyFlags::defaultNewNamedPropertyFlags();
  readOnly.writable = 0;
  readOnly.enumerable = 0;

  lv.first = JSObject::create(runtime);
  lv.second = JSObject::create(runtime);
  for (Handle<JSObject> obj :
       {Handle<JSObject>(lv.first), Handle<JSObject>(lv.second)}) {
    add(runtime, obj, "a", 10);
    add(runtime, obj, "b", 11, readOnly);
    add(runtime, obj, "c", 12);
  }
  lv.shared = lv.first->getClass(runtime);
  ASSERT_EQ(*lv.shared, lv.second->getClass(runtime));
  // A lookup builds the map of the shared class.
  ASSERT_TRUE(find(runtime, lv.second, "a").hasValue());

  {
    BuiltinObjectScope scope{runtime, lv.first, D};

    HiddenClass *clazz = lv.first->getClass(runtime);
    EXPECT_NE(*lv.shared, clazz);
    EXPECT_TRUE(clazz->isDictionary());
    EXPECT_FALSE(clazz->isDictionaryNoCache());
    EXPECT_FALSE(clazz->isSingleOwner());

    // The map is presized, and the shared class still has its own.
    lv.map = clazz->getPropertyMapForTest(runtime);
    EXPECT_EQ(3 + D, lv.map->getCapacityForTest());
    EXPECT_NE(nullptr, lv.shared->getPropertyMapForTest(runtime));
    EXPECT_NE(*lv.map, lv.shared->getPropertyMapForTest(runtime));

    // The storage is presized and empty.
    lv.storage = lv.first->getPropStorageForTest(runtime);
    ASSERT_NE(nullptr, *lv.storage);
    EXPECT_EQ(
        PropStorage::capacityForAllocationSize(
            heapAlignSize(PropStorage::allocationSize(3))),
        lv.storage->capacity());
    EXPECT_EQ(0u, lv.storage->size());

    expectKeys(runtime, lv.first, {"a", "b", "c"});
    expectSlot(runtime, lv.first, "a", 0);
    expectSlot(runtime, lv.first, "b", 1);
    expectSlot(runtime, lv.first, "c", 2);
    expectValue(runtime, lv.first, "a", 10);
    expectValue(runtime, lv.first, "b", 11);
    expectValue(runtime, lv.first, "c", 12);
    EXPECT_EQ(
        PropertyFlags::defaultNewNamedPropertyFlags(),
        find(runtime, lv.first, "a")->flags);
    EXPECT_EQ(readOnly, find(runtime, lv.first, "b")->flags);

    // The other object of the shared class is not affected.
    EXPECT_EQ(*lv.shared, lv.second->getClass(runtime));
    add(runtime, lv.second, "d", 13);
    expectValue(runtime, lv.second, "a", 10);
    expectValue(runtime, lv.second, "d", 13);
    EXPECT_FALSE(find(runtime, lv.first, "d").hasValue());

    // Filling the object to the count reallocates nothing.
    addNumbered(runtime, lv.first, 0, D);
    EXPECT_EQ(
        *lv.map, lv.first->getClass(runtime)->getPropertyMapForTest(runtime));
    EXPECT_EQ(*lv.storage, lv.first->getPropStorageForTest(runtime));
    EXPECT_EQ(3u, lv.storage->size());
  }

  EXPECT_TRUE(lv.first->getClass(runtime)->isSingleOwner());
  expectValue(runtime, lv.first, "a", 10);
  for (unsigned i = 0; i < D; ++i)
    expectValue(runtime, lv.first, numbered(i), i);
}

/// Opening a scope on an object with indirect storage copies the storage.
/// Fails if the new storage doesn't have the size and the elements of the
/// old one.
TEST_F(BuiltinObjectScopeTest, OpenWithIndirectStorage) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  addNumbered(runtime, lv.obj, 0, D + 2);

  {
    BuiltinObjectScope scope{runtime, lv.obj, 3};
    PropStorage *storage = lv.obj->getPropStorageForTest(runtime);
    ASSERT_NE(nullptr, storage);
    EXPECT_EQ(2u, storage->size());
    EXPECT_EQ(
        PropStorage::capacityForAllocationSize(
            heapAlignSize(PropStorage::allocationSize(5))),
        storage->capacity());
    expectValue(runtime, lv.obj, numbered(D), D);
    expectValue(runtime, lv.obj, numbered(D + 1), D + 1);
    addNumbered(runtime, lv.obj, D + 2, D + 5);
  }

  for (unsigned i = 0; i < D + 5; ++i)
    expectValue(runtime, lv.obj, numbered(i), i);
}

/// Opening a scope on an object cached by epoch bumps the parent-cache epoch,
/// as every other class change does, and keeps the object marked, so that the
/// adds in the scope and the changes after it bump the epoch too. Fails if the
/// presized class is installed without going through updateClass, or if it
/// loses the cached-using-epoch flag.
TEST_F(BuiltinObjectScopeTest, OpenBumpsEpoch) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  addNumbered(runtime, lv.obj, 0, 1);
  JSObject::setCachedUsingEpoch(lv.obj, runtime);
  ASSERT_TRUE(lv.obj->isCachedUsingEpoch(runtime));

  uint64_t epoch = runtime.getFullParentCacheEpoch();
  {
    BuiltinObjectScope scope{runtime, lv.obj, 1};
    EXPECT_NE(epoch, runtime.getFullParentCacheEpoch());
    EXPECT_TRUE(lv.obj->isCachedUsingEpoch(runtime));
    epoch = runtime.getFullParentCacheEpoch();
    addNumbered(runtime, lv.obj, 1, 2);
    EXPECT_NE(epoch, runtime.getFullParentCacheEpoch());
  }
  EXPECT_TRUE(lv.obj->isCachedUsingEpoch(runtime));
}

/// An empty scope publishes a class that can take an add. Fails if the map
/// is created with capacity zero, which doubling cannot grow.
TEST_F(BuiltinObjectScopeTest, EmptyScope) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwnerObject(runtime, lv.obj);
  EXPECT_EQ(nullptr, lv.obj->getPropStorageForTest(runtime));
  addNumbered(runtime, lv.obj, 0, 1);
  expectKeys(runtime, lv.obj, {"p0"});
  expectValue(runtime, lv.obj, "p0", 0);
}

/// A property can be deleted inside a scope. Fails if the freed slot is not
/// reused, if the reallocation of the map loses an entry, or if the count is
/// checked against the number of adds.
TEST_F(BuiltinObjectScopeTest, DeleteInsideScope) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{runtime, lv.obj, 4};
    addNumbered(runtime, lv.obj, 0, 4);
    del(runtime, lv.obj, "p1");
    addNumbered(runtime, lv.obj, 4, 5);
  }

  EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  expectSlot(runtime, lv.obj, "p4", 1);
  expectKeys(runtime, lv.obj, {"p0", "p2", "p3", "p4"});
  for (unsigned i : {0, 2, 3, 4})
    expectValue(runtime, lv.obj, numbered(i), i);
}

/// Closing a scope publishes a dictionary that an attribute change made
/// non-cacheable. Fails if closing skips such a class or keeps one of its
/// dictionary flags.
TEST_F(BuiltinObjectScopeTest, ClosePublishes) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{runtime, lv.obj, 2};
    addNumbered(runtime, lv.obj, 0, 2);
    makeReadOnly(runtime, lv.obj, "p0");
    ASSERT_TRUE(lv.obj->getClass(runtime)->isDictionaryNoCache());
  }

  HiddenClass *clazz = lv.obj->getClass(runtime);
  EXPECT_TRUE(clazz->isSingleOwner());
  EXPECT_FALSE(clazz->isDictionary());
  EXPECT_FALSE(clazz->isDictionaryNoCache());
  EXPECT_FALSE(find(runtime, lv.obj, "p0")->flags.writable);
  EXPECT_TRUE(find(runtime, lv.obj, "p1")->flags.writable);
}

/// An object with more than 64 properties stays a dictionary and is made
/// cacheable. Fails if closing publishes it or leaves it non-cacheable.
TEST_F(BuiltinObjectScopeTest, CloseAbove64) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr unsigned kCount = HiddenClass::kDictionaryThreshold + 1;

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{
        runtime, lv.obj, kCount, BuiltinObjectScope::Count::AtMost};
    addNumbered(runtime, lv.obj, 0, kCount);
    makeReadOnly(runtime, lv.obj, "p0");
    ASSERT_TRUE(lv.obj->getClass(runtime)->isDictionaryNoCache());
  }

  HiddenClass *clazz = lv.obj->getClass(runtime);
  EXPECT_TRUE(clazz->isDictionary());
  EXPECT_FALSE(clazz->isDictionaryNoCache());
  EXPECT_FALSE(clazz->isSingleOwner());
}

/// Opening a scope on a lazy function defines its properties first, and they
/// are not part of the count. They are the ones an ordinary initialization
/// gives. Fails if the scope converts the lazy class.
TEST_F(BuiltinObjectScopeTest, LazyFunction) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
    PinnedValue<NativeFunction> fn;
    PinnedValue<NativeFunction> ordinary;
    PinnedValue<> nameValue;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  sym(runtime, "lazyFn", lv.name);
  lv.fn = NativeFunction::create(runtime, nullptr, doNothing, *lv.name, 3);
  lv.ordinary =
      NativeFunction::create(runtime, nullptr, doNothing, *lv.name, 3);
  JSObject::initializeLazyObject(runtime, lv.ordinary);
  ASSERT_TRUE(lv.fn->isLazy(runtime));
  {
    BuiltinObjectScope scope{runtime, lv.fn, 1};
    EXPECT_FALSE(lv.fn->isLazy(runtime));
    addNumbered(runtime, lv.fn, 0, 1);
  }

  EXPECT_FALSE(lv.fn->isLazy(runtime));
  EXPECT_TRUE(lv.fn->getClass(runtime)->isSingleOwner());
  EXPECT_EQ(
      lv.ordinary->getClass(runtime)->getNumProperties() + 1,
      lv.fn->getClass(runtime)->getNumProperties());
  for (const char *name : {"length", "name"}) {
    auto desc = find(runtime, lv.ordinary, name);
    ASSERT_TRUE(desc.hasValue()) << name;
    expectSlot(runtime, lv.fn, name, desc->slot);
  }
  expectValue(runtime, lv.fn, "length", 3);
  expectValue(runtime, lv.fn, "p0", 0);
  auto res = JSObject::getNamed_RJS(
      lv.fn, runtime, Predefined::getSymbolID(Predefined::name));
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  lv.nameValue = std::move(*res);
  ASSERT_TRUE(lv.nameValue->isString());
  EXPECT_STRINGPRIM(createUTF16Ref(u"lazyFn"), *lv.nameValue);
}

/// An add to a published object with 64 properties and a free slot takes the
/// free slot. Fails if the add takes the property count as the slot: it is
/// the slot of the last property.
TEST_F(BuiltinObjectScopeTest, ThresholdWithFreeSlot) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr unsigned kCount = HiddenClass::kDictionaryThreshold + 1;

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{
        runtime, lv.obj, kCount, BuiltinObjectScope::Count::AtMost};
    addNumbered(runtime, lv.obj, 0, kCount);
    del(runtime, lv.obj, "p0");
  }
  ASSERT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  ASSERT_EQ(kCount - 1, lv.obj->getClass(runtime)->getNumProperties());

  addNumbered(runtime, lv.obj, kCount, kCount + 1);
  EXPECT_TRUE(lv.obj->getClass(runtime)->isDictionary());
  expectValue(runtime, lv.obj, numbered(kCount), kCount);
  expectValue(runtime, lv.obj, numbered(kCount - 1), kCount - 1);
}

/// The class of a published object keeps its map in a collection when only
/// the object is held. In a MallocGC slow-debug build, which clears the map
/// of every class that is not in a handle, this fails if clearPropertyMap
/// does not exempt a single-owner class.
TEST_F(BuiltinObjectScopeTest, SurvivesCollectionUnrooted) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{runtime, lv.obj, D + 2};
    addNumbered(runtime, lv.obj, 0, D + 2);
  }
  ASSERT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());

  runtime.collect("test");

  for (unsigned i = 0; i < D + 2; ++i)
    expectValue(runtime, lv.obj, numbered(i), i);
}

/// A scope opened with an upper bound accepts fewer properties. Fails (the
/// assertion in the destructor fires) if AtMost is checked as Exact.
TEST_F(BuiltinObjectScopeTest, AtMostWithFewer) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{
        runtime, lv.obj, 10, BuiltinObjectScope::Count::AtMost};
    addNumbered(runtime, lv.obj, 0, 4);
  }
  EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  expectKeys(runtime, lv.obj, {"p0", "p1", "p2", "p3"});
}

/// An object filled with the direct add is the same as one filled through
/// defineOwnProperty, across the boundary between direct and indirect slots,
/// while the scopes are open and after they close. Fails if the direct add
/// gets a store, a slot, a property or class flag, the property count or the
/// size of the storage wrong.
TEST_F(BuiltinObjectScopeTest, DirectAddSameAsGeneral) {
  struct : public Locals {
    PinnedValue<JSObject> direct;
    PinnedValue<JSObject> general;
    PinnedValue<PropertyAccessor> directAccessor;
    PinnedValue<PropertyAccessor> generalAccessor;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  DefinePropertyFlags accessorFlags{};
  accessorFlags.setEnumerable = 1;
  accessorFlags.setConfigurable = 1;
  accessorFlags.setGetter = 1;
  accessorFlags.setSetter = 1;
  accessorFlags.enumerable = 0;
  accessorFlags.configurable = 1;

  DefinePropertyFlags constantFlags =
      DefinePropertyFlags::getNewNonEnumerableFlags();
  constantFlags.writable = 0;
  constantFlags.configurable = 0;

  lv.direct = JSObject::create(runtime);
  lv.general = JSObject::create(runtime);
  lv.directAccessor = PropertyAccessor::create(
      runtime,
      Runtime::makeNullHandle<Callable>(),
      Runtime::makeNullHandle<Callable>());
  lv.generalAccessor = PropertyAccessor::create(
      runtime,
      Runtime::makeNullHandle<Callable>(),
      Runtime::makeNullHandle<Callable>());

  std::vector<std::string> names;
  for (unsigned i = 0; i < D; ++i)
    names.push_back(numbered(i));
  names.insert(names.end(), {"accessor", "constant", "last"});

  auto expectSame = [&]() {
    HiddenClass *directClass = lv.direct->getClass(runtime);
    HiddenClass *generalClass = lv.general->getClass(runtime);
    EXPECT_EQ(D + 3, directClass->getNumProperties());
    EXPECT_EQ(D + 3, generalClass->getNumProperties());
    EXPECT_TRUE(directClass->getFlags() == generalClass->getFlags());
    EXPECT_TRUE(directClass->getFlags().mayHaveAccessor);
    PropStorage *directStorage = lv.direct->getPropStorageForTest(runtime);
    PropStorage *generalStorage = lv.general->getPropStorageForTest(runtime);
    ASSERT_NE(nullptr, directStorage);
    ASSERT_NE(nullptr, generalStorage);
    EXPECT_EQ(3u, directStorage->size());
    EXPECT_EQ(3u, generalStorage->size());

    expectKeys(runtime, lv.direct, names);
    expectKeys(runtime, lv.general, names);
    for (const std::string &name : names) {
      auto directDesc = find(runtime, lv.direct, name);
      auto generalDesc = find(runtime, lv.general, name);
      ASSERT_TRUE(directDesc.hasValue()) << name;
      ASSERT_TRUE(generalDesc.hasValue()) << name;
      EXPECT_TRUE(directDesc->flags == generalDesc->flags) << name;
      EXPECT_EQ(generalDesc->slot, directDesc->slot) << name;
      if (name == "accessor")
        continue;
      lv.value = slotValue(runtime, lv.general, name);
      EXPECT_EQ(
          lv.value->getRaw(), slotValue(runtime, lv.direct, name).getRaw())
          << name;
    }
    // slotValue allocates, so it must run before the accessor is read.
    auto raw = slotValue(runtime, lv.direct, "accessor").getRaw();
    EXPECT_EQ(lv.directAccessor.getHermesValue().getRaw(), raw);
    raw = slotValue(runtime, lv.general, "accessor").getRaw();
    EXPECT_EQ(lv.generalAccessor.getHermesValue().getRaw(), raw);
    // The expected values, so that two equal wrong ones do not pass.
    for (unsigned i = 0; i < D; ++i)
      expectValue(runtime, lv.direct, numbered(i), i);
    expectValue(runtime, lv.direct, "constant", 5);
    expectValue(runtime, lv.direct, "last", 7);
  };

  {
    BuiltinObjectScope directScope{runtime, lv.direct, D + 3};
    BuiltinObjectScope generalScope{runtime, lv.general, D + 3};

    for (unsigned i = 0; i < D; ++i) {
      lv.value = HermesValue::encodeTrustedNumberValue(i);
      addDirect(runtime, lv.direct, numbered(i), lv.value);
      addGeneral(runtime, lv.general, numbered(i), lv.value);
    }
    addDirect(runtime, lv.direct, "accessor", lv.directAccessor, accessorFlags);
    addGeneral(
        runtime, lv.general, "accessor", lv.generalAccessor, accessorFlags);
    lv.value = HermesValue::encodeTrustedNumberValue(5);
    addDirect(runtime, lv.direct, "constant", lv.value, constantFlags);
    addGeneral(runtime, lv.general, "constant", lv.value, constantFlags);
    lv.value = HermesValue::encodeTrustedNumberValue(7);
    addDirect(runtime, lv.direct, "last", lv.value);
    addGeneral(runtime, lv.general, "last", lv.value);

    expectSame();
  }

  expectSame();
  EXPECT_TRUE(lv.direct->getClass(runtime)->isSingleOwner());
  EXPECT_TRUE(lv.general->getClass(runtime)->isSingleOwner());
}

/// JSObject::newPropertyFlags gives a new property the flags that
/// defineOwnProperty gives it, for every combination of the bits that the
/// conversion reads. Fails if newPropertyFlags and the copy of the conversion
/// in JSObject::addOwnProperty differ. One difference shows only in a Release
/// build: addOwnProperty's copy not clearing the writable bits of an accessor,
/// because a debug build clears those bits before the general path, which
/// asserts that they are clear.
TEST_F(BuiltinObjectScopeTest, NewPropertyFlagsSameAsGeneral) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
    PinnedValue<SymbolID> name;
    PinnedValue<PropertyAccessor> accessor;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  sym(runtime, "p", lv.name);
  lv.accessor = PropertyAccessor::create(
      runtime,
      Runtime::makeNullHandle<Callable>(),
      Runtime::makeNullHandle<Callable>());

  // One bit of the counter for each bit that the conversion reads.
  for (unsigned bits = 0; bits < (1u << 9); ++bits) {
    DefinePropertyFlags dpf{};
    dpf.setEnumerable = bits & 1;
    dpf.enumerable = (bits >> 1) & 1;
    dpf.setWritable = (bits >> 2) & 1;
    dpf.writable = (bits >> 3) & 1;
    dpf.setConfigurable = (bits >> 4) & 1;
    dpf.configurable = (bits >> 5) & 1;
    // On an ordinary object this only marks the property. The internal setter
    // runs on a write, and nothing here writes.
    dpf.enableInternalSetter = (bits >> 6) & 1;
    dpf.setGetter = (bits >> 7) & 1;
    dpf.setSetter = (bits >> 8) & 1;
    // Not read by the conversion: defineOwnProperty wants it for a value and
    // rejects it for an accessor.
    dpf.setValue = !dpf.isAccessor();

    DefinePropertyFlags generalDpf = dpf;
#ifndef NDEBUG
    // defineOwnProperty asserts that an accessor comes without the writable
    // bits. The conversion ignores them, so the result must be the same as
    // without them. In Release the general path gets them too.
    if (dpf.isAccessor()) {
      generalDpf.setWritable = 0;
      generalDpf.writable = 0;
    }
#endif

    lv.obj = JSObject::create(runtime);
    auto res = JSObject::defineOwnProperty(
        lv.obj,
        runtime,
        *lv.name,
        generalDpf,
        dpf.isAccessor() ? Handle<>(lv.accessor)
                         : Runtime::getUndefinedValue());
    ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    ASSERT_TRUE(*res);
    NamedPropertyDescriptor desc;
    ASSERT_TRUE(
        JSObject::getOwnNamedDescriptor(lv.obj, runtime, *lv.name, desc));
    // The whole word: the general path sets no flag besides the conversion's.
    EXPECT_EQ(desc.flags._flags, JSObject::newPropertyFlags(dpf)._flags)
        << "DefinePropertyFlags " << dpf._flags;
  }
}

/// The direct and the general add can alternate on one object. Fails if either
/// leaves the map or the storage in a state the other does not expect.
TEST_F(BuiltinObjectScopeTest, DirectAddMixedWithGeneral) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  std::vector<std::string> names;
  {
    BuiltinObjectScope scope{runtime, lv.obj, 2 * D};
    for (unsigned i = 0; i < 2 * D; ++i) {
      names.push_back(numbered(i));
      if (i % 2 == 0)
        addNumberedDirect(runtime, lv.obj, i, i + 1);
      else
        addNumbered(runtime, lv.obj, i, i + 1);
    }
  }
  expectKeys(runtime, lv.obj, names);
  for (unsigned i = 0; i < 2 * D; ++i) {
    expectSlot(runtime, lv.obj, numbered(i), i);
    expectValue(runtime, lv.obj, numbered(i), i);
  }
}

/// A direct add takes the slot that a delete has freed, without changing the
/// size of the storage, and the next one appends again. The deleted property
/// keeps its descriptor in the map, and the bound counts it, so there is room.
/// Fails if the direct add doesn't reuse the slot, or resizes the storage for a
/// slot that it already has.
TEST_F(BuiltinObjectScopeTest, DirectAddReusesDeletedSlot) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  DefinePropertyFlags constantFlags =
      DefinePropertyFlags::getNewNonEnumerableFlags();
  constantFlags.writable = 0;
  constantFlags.configurable = 0;

  std::vector<std::string> names;
  for (unsigned i = 0; i < D + 3; ++i) {
    if (i != D + 1)
      names.push_back(numbered(i));
  }
  names.insert(names.end(), {"reused", "appended"});

  auto check = [&]() {
    expectKeys(runtime, lv.obj, names);
    for (unsigned i = 0; i < D + 3; ++i) {
      if (i == D + 1)
        continue;
      expectSlot(runtime, lv.obj, numbered(i), i);
      expectValue(runtime, lv.obj, numbered(i), i);
    }
    expectSlot(runtime, lv.obj, "reused", D + 1);
    expectValue(runtime, lv.obj, "reused", 100);
    EXPECT_TRUE(
        JSObject::newPropertyFlags(constantFlags) ==
        find(runtime, lv.obj, "reused")->flags);
    expectSlot(runtime, lv.obj, "appended", D + 3);
    expectValue(runtime, lv.obj, "appended", 101);
    EXPECT_EQ(4u, lv.obj->getPropStorageForTest(runtime)->size());
  };

  lv.obj = JSObject::create(runtime);
  {
    // D + 4 properties at the end, and the descriptor of the deleted one.
    BuiltinObjectScope scope{
        runtime, lv.obj, D + 5, BuiltinObjectScope::Count::AtMost};
    addNumberedDirect(runtime, lv.obj, 0, D + 3);
    // The last slot but one, so that the storage has a slot above the freed
    // one.
    del(runtime, lv.obj, numbered(D + 1));
    ASSERT_EQ(3u, lv.obj->getPropStorageForTest(runtime)->size());

    lv.value = HermesValue::encodeTrustedNumberValue(100);
    addDirect(runtime, lv.obj, "reused", lv.value, constantFlags);
    EXPECT_EQ(3u, lv.obj->getPropStorageForTest(runtime)->size());
    expectValue(runtime, lv.obj, numbered(D + 2), D + 2);

    lv.value = HermesValue::encodeTrustedNumberValue(101);
    addDirect(runtime, lv.obj, "appended", lv.value);
    check();
  }

  EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  check();
}

/// Direct adds to an object that had indirect storage before the scope append
/// to the storage and give the same object as general adds. Fails if the slot
/// is not made relative to the indirect storage, or if the elements from before
/// the scope are lost.
TEST_F(BuiltinObjectScopeTest, DirectAddAfterIndirectStorageExists) {
  struct : public Locals {
    PinnedValue<JSObject> direct;
    PinnedValue<JSObject> general;
    PinnedValue<> value;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr unsigned kOld = D + 2;
  constexpr unsigned kNew = 3;

  DefinePropertyFlags constantFlags =
      DefinePropertyFlags::getNewNonEnumerableFlags();
  constantFlags.writable = 0;
  constantFlags.configurable = 0;

  std::vector<std::string> names;
  for (unsigned i = 0; i < kOld + kNew; ++i)
    names.push_back(numbered(i));

  auto expectSame = [&]() {
    expectKeys(runtime, lv.direct, names);
    expectKeys(runtime, lv.general, names);
    EXPECT_TRUE(
        lv.direct->getClass(runtime)->getFlags() ==
        lv.general->getClass(runtime)->getFlags());
    EXPECT_EQ(
        kOld + kNew - D, lv.direct->getPropStorageForTest(runtime)->size());
    EXPECT_EQ(
        kOld + kNew - D, lv.general->getPropStorageForTest(runtime)->size());
    for (unsigned i = 0; i < kOld + kNew; ++i) {
      auto directDesc = find(runtime, lv.direct, names[i]);
      auto generalDesc = find(runtime, lv.general, names[i]);
      ASSERT_TRUE(directDesc.hasValue()) << names[i];
      ASSERT_TRUE(generalDesc.hasValue()) << names[i];
      EXPECT_TRUE(directDesc->flags == generalDesc->flags) << names[i];
      EXPECT_EQ(generalDesc->slot, directDesc->slot) << names[i];
      expectValue(runtime, lv.direct, names[i], i);
      expectValue(runtime, lv.general, names[i], i);
    }
  };

  lv.direct = JSObject::create(runtime);
  lv.general = JSObject::create(runtime);
  for (unsigned i = 0; i < kOld; ++i) {
    lv.value = HermesValue::encodeTrustedNumberValue(i);
    addGeneral(runtime, lv.direct, names[i], lv.value);
    addGeneral(runtime, lv.general, names[i], lv.value);
  }
  ASSERT_NE(nullptr, lv.direct->getPropStorageForTest(runtime));
  ASSERT_EQ(kOld - D, lv.direct->getPropStorageForTest(runtime)->size());

  {
    BuiltinObjectScope directScope{runtime, lv.direct, kNew};
    BuiltinObjectScope generalScope{runtime, lv.general, kNew};
    for (unsigned i = kOld; i < kOld + kNew; ++i) {
      // Not all with the same flags.
      DefinePropertyFlags dpf = i == kOld
          ? constantFlags
          : DefinePropertyFlags::getNewNonEnumerableFlags();
      lv.value = HermesValue::encodeTrustedNumberValue(i);
      addDirect(runtime, lv.direct, names[i], lv.value, dpf);
      addGeneral(runtime, lv.general, names[i], lv.value, dpf);
    }
    expectSame();
  }

  expectSame();
  EXPECT_TRUE(lv.direct->getClass(runtime)->isSingleOwner());
  EXPECT_TRUE(lv.general->getClass(runtime)->isSingleOwner());
}

/// A direct add of a number that has to be boxed allocates the box. Fails, in
/// a build that boxes doubles and moves the heap at every allocation, if the
/// object, its class, its map or its storage is read before the value is
/// encoded.
TEST_F(BuiltinObjectScopeTest, DirectAddBoxedNumber) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
    PinnedValue<JSObject> values[D];
    PinnedValue<> number;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  for (unsigned i = 0; i < D; ++i)
    lv.values[i] = JSObject::create(runtime);
  lv.number = HermesValue::encodeTrustedNumberValue(0.1);
  {
    BuiltinObjectScope scope{runtime, lv.obj, D + 1};
    for (unsigned i = 0; i < D; ++i)
      addDirect(runtime, lv.obj, numbered(i), lv.values[i]);
    addDirect(runtime, lv.obj, "number", lv.number);
  }

  EXPECT_EQ(D + 1, lv.obj->getClass(runtime)->getNumProperties());
  for (unsigned i = 0; i < D; ++i) {
    HermesValue value = slotValue(runtime, lv.obj, numbered(i));
    ASSERT_TRUE(value.isObject()) << i;
    EXPECT_EQ(*lv.values[i], value.getObject()) << i;
  }
  expectValue(runtime, lv.obj, "number", 0.1);
#ifdef HERMESVM_BOXED_DOUBLES
  auto desc = find(runtime, lv.obj, "number");
  ASSERT_TRUE(desc.hasValue());
  EXPECT_TRUE(
      JSObject::getNamedSlotValueUnsafe(*lv.obj, runtime, *desc)
          .isBoxedDouble());
#endif
}

/// A scope opened with an upper bound accepts fewer direct adds. Fails if a
/// direct add does not count its property in the class, or (the assertion in
/// the destructor fires) if AtMost is checked as Exact.
TEST_F(BuiltinObjectScopeTest, AtMostWithFewerDirect) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.obj = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{
        runtime, lv.obj, D + 6, BuiltinObjectScope::Count::AtMost};
    addNumberedDirect(runtime, lv.obj, 0, D + 2);
  }
  EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  EXPECT_EQ(D + 2, lv.obj->getClass(runtime)->getNumProperties());
  for (unsigned i = 0; i < D + 2; ++i)
    expectValue(runtime, lv.obj, numbered(i), i);
}

/// A direct add to an object cached by epoch bumps the parent-cache epoch, and
/// one to another object does not. Fails if the increment is dropped, or done
/// unconditionally.
TEST_F(BuiltinObjectScopeTest, DirectAddEpoch) {
  struct : public Locals {
    PinnedValue<JSObject> marked;
    PinnedValue<JSObject> unmarked;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.marked = JSObject::create(runtime);
  addNumbered(runtime, lv.marked, 0, 1);
  JSObject::setCachedUsingEpoch(lv.marked, runtime);
  lv.unmarked = JSObject::create(runtime);
  {
    BuiltinObjectScope scope{runtime, lv.marked, 1};
    ASSERT_TRUE(lv.marked->isCachedUsingEpoch(runtime));
    uint64_t epoch = runtime.getFullParentCacheEpoch();
    addNumberedDirect(runtime, lv.marked, 1, 2);
    EXPECT_NE(epoch, runtime.getFullParentCacheEpoch());
  }
  {
    BuiltinObjectScope scope{runtime, lv.unmarked, 1};
    ASSERT_FALSE(lv.unmarked->isCachedUsingEpoch(runtime));
    uint64_t epoch = runtime.getFullParentCacheEpoch();
    addNumberedDirect(runtime, lv.unmarked, 0, 1);
    EXPECT_EQ(epoch, runtime.getFullParentCacheEpoch());
  }
}

/// A direct add to an object watched by the runtime resets the facts that
/// depend on it, and one to another object does not. Fails if the notification
/// is dropped, or done unconditionally.
TEST_F(BuiltinObjectScopeTest, DirectAddWatched) {
  struct : public Locals {
    PinnedValue<JSObject> watched;
    PinnedValue<JSObject> cached;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.watched = JSObject::create(runtime);
  JSObject::setWatchedByRuntime(lv.watched, runtime);
  lv.cached = JSObject::create(runtime);
  JSObject::setCachedUsingEpoch(lv.cached, runtime);
  {
    BuiltinObjectScope scope{runtime, lv.watched, 1};
    runtime.arrayIterationFacts.known = true;
    addNumberedDirect(runtime, lv.watched, 0, 1);
    EXPECT_FALSE(runtime.arrayIterationFacts.known);
  }
  {
    BuiltinObjectScope scope{runtime, lv.cached, 1};
    runtime.arrayIterationFacts.known = true;
    addNumberedDirect(runtime, lv.cached, 0, 1);
    EXPECT_TRUE(runtime.arrayIterationFacts.known);
  }
  runtime.arrayIterationFacts = {};
}

/// A direct add that finds the property map full aborts in every build. Fails
/// if the check of the map is removed.
TEST_F(BuiltinObjectScopeTest, DirectAddMapFullDies) {
  auto overfillMap = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 2};
    addNumberedDirect(runtime, lv.obj, 0, 2);
    if (lv.obj->getClass(runtime)
            ->getPropertyMapForTest(runtime)
            ->getCapacityForTest() != 2)
      hermes::hermes_fatal("test setup");
    addNumberedDirect(runtime, lv.obj, 2, 3);
  };
  EXPECT_DEATH_IF_SUPPORTED(overfillMap(), "property map is full");
}

/// A direct add that finds no room in the slot storage aborts in every build.
/// The map has room, because general adds have grown it. The first case has no
/// indirect storage at all and fails if the check for that is removed; the
/// second has a storage with every element used and fails if the check of its
/// capacity is removed.
TEST_F(BuiltinObjectScopeTest, DirectAddStorageFullDies) {
  auto overfillStorage = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 2};
    for (unsigned i = 0; i < D; ++i)
      addGeneral(runtime, lv.obj, numbered(i), Runtime::getUndefinedValue());
    if (lv.obj->getClass(runtime)
                ->getPropertyMapForTest(runtime)
                ->getCapacityForTest() <= D ||
        lv.obj->getPropStorageForTest(runtime))
      hermes::hermes_fatal("test setup");
    addNumberedDirect(runtime, lv.obj, D, D + 1);
  };
  EXPECT_DEATH_IF_SUPPORTED(overfillStorage(), "slot storage is full");

  auto overfillAllocatedStorage = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 2};
    // General adds grow the map and the storage at different counts. Stop when
    // the storage has no unused element and the map has an unused descriptor.
    // Nothing is deleted, so every descriptor of the map is a property.
    auto storageFullMapNot = [this, &lv]() {
      PropStorage *storage = lv.obj->getPropStorageForTest(runtime);
      HiddenClass *clazz = lv.obj->getClass(runtime);
      return storage && storage->size() == storage->capacity() &&
          clazz->getPropertyMapForTest(runtime)->getCapacityForTest() >
          clazz->getNumProperties();
    };
    unsigned n = 0;
    for (; n < 1000 && !storageFullMapNot(); ++n)
      addGeneral(runtime, lv.obj, numbered(n), Runtime::getUndefinedValue());
    if (!storageFullMapNot())
      hermes::hermes_fatal("test setup");
    addNumberedDirect(runtime, lv.obj, n, n + 1);
  };
  EXPECT_DEATH_IF_SUPPORTED(overfillAllocatedStorage(), "slot storage is full");
}

#ifndef NDEBUG
/// The direct add asserts what it requires of its caller. Each case fails if
/// its assertion is removed.
TEST_F(BuiltinObjectScopeTest, DirectAddAssertions) {
  auto addTwice = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 2};
    addNumberedDirect(runtime, lv.obj, 0, 1);
    addNumberedDirect(runtime, lv.obj, 0, 1);
  };
  EXPECT_DEATH_IF_SUPPORTED(addTwice(), "direct add of a property that exists");

  auto addOutsideScope = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    addNumberedDirect(runtime, lv.obj, 0, 1);
  };
  EXPECT_DEATH_IF_SUPPORTED(
      addOutsideScope(),
      "direct add to an object that is not under construction");

  auto addIndexLike = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 1};
    addDirect(runtime, lv.obj, "0", Runtime::getUndefinedValue());
  };
  EXPECT_DEATH_IF_SUPPORTED(addIndexLike(), "direct add of an index-like name");

  auto addWrongAccessor = [this]() {
    struct : public Locals {
      PinnedValue<JSObject> obj;
    } lv;
    LocalsRAII lraii{runtime, &lv};
    lv.obj = JSObject::create(runtime);
    BuiltinObjectScope scope{runtime, lv.obj, 1};
    DefinePropertyFlags dpf{};
    dpf.setGetter = 1;
    if (!JSObject::newPropertyFlags(dpf).accessor)
      hermes::hermes_fatal("test setup");
    addDirect(runtime, lv.obj, "p", Runtime::getUndefinedValue(), dpf);
  };
  EXPECT_DEATH_IF_SUPPORTED(
      addWrongAccessor(),
      "direct add of an accessor that is not a PropertyAccessor");
}
#endif

/// A PutById that adds a property to a published object is not cached. Fails
/// (the assertion in tryCacheAddProperty fires) if the recording site does
/// not skip a single-owner start class.
TEST_F(BuiltinObjectScopeTest, NamedAddIsNotCached) {
  struct : public Locals {
    PinnedValue<Callable> fn;
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  hermes::hbc::CompileFlags flags;
  auto fnRes = runtime.run("(function(o){ o.zzz1 = 1; })", "", flags);
  ASSERT_EQ(ExecutionStatus::RETURNED, fnRes.getStatus());
  lv.fn.castAndSetHermesValue<Callable>(*fnRes);

  makeSingleOwnerObject(runtime, lv.obj);
  auto callRes = Callable::executeCall1(
      lv.fn, runtime, Runtime::getUndefinedValue(), lv.obj.getHermesValue());
  ASSERT_EQ(ExecutionStatus::RETURNED, callRes.getStatus());
  EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner());
  expectValue(runtime, lv.obj, "zzz1", 1);
}

/// A computed put that adds a property to a published object is not cached,
/// while the same put on an object with an ordinary class is. Fails (the
/// assertion in tryCacheComputedAdd fires) if the recording site does not
/// skip a single-owner start class.
TEST_F(BuiltinObjectScopeTest, ComputedAddIsNotCached) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
    PinnedValue<> key;
    PinnedValue<> value;
    PinnedValue<JSObject> proto;
    PinnedValue<JSObject> ordinary;
    PinnedValue<JSObject> obj;
    PinnedValue<HiddenClass> startClass;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  ComputedPropertyCache &cache = runtime.getComputedPropertyCache();

  // Only an add with a uniqued key is ever recorded.
  SymbolID name = sym(runtime, "zzz2", lv.name);
  lv.key =
      HermesValue::encodeStringValue(runtime.getStringPrimFromSymbolID(name));
  lv.value = HermesValue::encodeTrustedNumberValue(1);
  makeSingleOwnerObject(runtime, lv.obj);
  lv.ordinary = JSObject::create(runtime);
  // Mark the prototype now, so that recording an add doesn't allocate: a
  // collection could clear the entry before it is looked up.
  lv.proto = lv.obj->getParent(runtime);
  JSObject::setCachedUsingEpoch(lv.proto, runtime);
  cache.clear();

  // The control: this put is recorded for an ordinary start class.
  lv.startClass = lv.ordinary->getClass(runtime);
  auto res = JSObject::putComputed_RJS(lv.ordinary, runtime, lv.key, lv.value);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_NE(
      nullptr,
      cache.lookup(
          CompressedPointer::encodeNonNull(*lv.startClass, runtime), name));

  lv.startClass = lv.obj->getClass(runtime);
  res = JSObject::putComputed_RJS(lv.obj, runtime, lv.key, lv.value);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_EQ(
      nullptr,
      cache.lookup(
          CompressedPointer::encodeNonNull(*lv.startClass, runtime), name));
  EXPECT_NE(*lv.startClass, lv.obj->getClass(runtime));
  expectValue(runtime, lv.obj, "zzz2", 1);
}

/// The fixture of the tests of the built-in objects after the runtime has been
/// created, with the default configuration of the runtime tests.
class BuiltinObjectsTest : public RuntimeTestFixture {};

/// Every built-in object that is filled in a scope has a single-owner class,
/// except that the global object may have too many properties for one. Fails if
/// the scope of one of them is missing, or if the class of one is a dictionary
/// because of a change made after its scope. Fails too if HermesInternal can be
/// extended.
TEST_F(BuiltinObjectsTest, BuiltinsAreSingleOwner) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  /// A built-in object that a field of the runtime refers to.
  struct Field {
    const char *name;
    Handle<JSObject> obj;
  };
  const Field fields[] = {
      {"Object.prototype", runtime.objectPrototype},
      {"Error.prototype", runtime.ErrorPrototype},
      {"CallSite.prototype", runtime.callSitePrototype},
      {"String.prototype", runtime.stringPrototype},
      {"BigInt.prototype", runtime.bigintPrototype},
      {"Function.prototype", runtime.functionPrototype},
      {"Number.prototype", runtime.numberPrototype},
      {"Date.prototype", runtime.datePrototype},
      {"RegExp.prototype", runtime.regExpPrototype},
      {"Array.prototype", runtime.arrayPrototype},
      {"ArrayBuffer.prototype", runtime.arrayBufferPrototype},
      {"DataView.prototype", runtime.dataViewPrototype},
      {"%TypedArray%.prototype", runtime.typedArrayBasePrototype},
      {"Set.prototype", runtime.setPrototype},
      {"Map.prototype", runtime.mapPrototype},
      {"WeakMap.prototype", runtime.weakMapPrototype},
      {"WeakSet.prototype", runtime.weakSetPrototype},
      {"Symbol.prototype", runtime.symbolPrototype},
      {"%GeneratorPrototype%", runtime.generatorPrototype},
  };
  for (const Field &field : fields)
    EXPECT_TRUE(field.obj->getClass(runtime)->isSingleOwner()) << field.name;

  for (const char *name :
       {"Object",
        "Number",
        "RegExp",
        "Symbol",
        "Math",
        "Reflect",
        "HermesInternal"}) {
    sym(runtime, name, lv.name);
    auto res = JSObject::getNamed_RJS(runtime.getGlobal(), runtime, *lv.name);
    ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus()) << name;
    ASSERT_TRUE((*res)->isObject()) << name;
    lv.obj.castAndSetHermesValue<JSObject>(res->getHermesValue());
    EXPECT_TRUE(lv.obj->getClass(runtime)->isSingleOwner()) << name;
  }
  // HermesInternal is the last object of the loop.
  EXPECT_FALSE(lv.obj->isExtensible(runtime));

  HiddenClass *global = runtime.getGlobal()->getClass(runtime);
  EXPECT_TRUE(
      global->isSingleOwner() ||
      (global->isDictionary() && !global->isDictionaryNoCache()));
}

/// Small built-in objects that are filled alike still share a class. Fails if
/// one of them is filled in a scope.
TEST_F(BuiltinObjectsTest, SharedClassesStayShared) {
  /// Two built-in objects with the same class.
  struct Pair {
    const char *name;
    Handle<JSObject> first;
    Handle<JSObject> second;
  };
  const Pair pairs[] = {
      {"typed array constructors",
       runtime.Int8ArrayConstructor,
       runtime.Float64ArrayConstructor},
      {"typed array prototypes",
       runtime.Int8ArrayPrototype,
       runtime.Float64ArrayPrototype},
      {"error prototypes",
       runtime.TypeErrorPrototype,
       runtime.RangeErrorPrototype},
      {"error constructors",
       runtime.TypeErrorConstructor,
       runtime.RangeErrorConstructor},
      {"weak collection constructors",
       runtime.weakSetConstructor,
       runtime.weakMapConstructor},
  };
  for (const Pair &pair : pairs) {
    HiddenClass *clazz = pair.first->getClass(runtime);
    EXPECT_EQ(clazz, pair.second->getClass(runtime)) << pair.name;
    EXPECT_FALSE(clazz->isSingleOwner()) << pair.name;
  }
}

/// A for-in loop over an ordinary object fills the for-in cache of its class
/// when the prototype is Object.prototype, both before and after a property is
/// added to Object.prototype. The object has eight own properties because the
/// result isn't cached if too much of it comes from the prototypes. Fails if
/// the class of Object.prototype, or the class that replaces it, is a
/// dictionary, and if the add keeps the class: the names of the first loop are
/// then used again.
TEST_F(BuiltinObjectsTest, ForInCacheUnderObjectPrototype) {
  struct : public Locals {
    PinnedValue<JSObject> obj;
    PinnedValue<ArrayStorageSmall> firstCache;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  /// Loops over a new object with eight properties and returns the object.
  const char *loop =
      "var o = {a:1,b:2,c:3,d:4,e:5,f:6,g:7,h:8}; for (var k in o) {} o;";
  hermes::hbc::CompileFlags flags;

  auto res = runtime.run(loop, "", flags);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  lv.obj.castAndSetHermesValue<JSObject>(*res);
  lv.firstCache = lv.obj->getClass(runtime)->getForInCache(runtime);
  ASSERT_NE(nullptr, *lv.firstCache);

  res = runtime.run("Object.prototype.zzz = 1;", "", flags);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());

  res = runtime.run(loop, "", flags);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  lv.obj.castAndSetHermesValue<JSObject>(*res);
  ArrayStorageSmall *secondCache =
      lv.obj->getClass(runtime)->getForInCache(runtime);
  EXPECT_NE(nullptr, secondCache);
  // The second object can have the class of the first one. The second loop must
  // then have found that class's old cache invalid and replaced it.
  EXPECT_NE(*lv.firstCache, secondCache);
}

/// A runtime can be created without the built-ins that are optional. (The
/// microtask queue is not: the Runtime constructor requires it.) Fails (the
/// assertion in ~BuiltinObjectScope fires) if the count of a scope whose
/// contents depend on these options is exact, or if the shorter HermesInternal
/// object has no single-owner class or can be extended.
TEST(BuiltinObjectsConfigTest, MinimalConfiguration) {
  std::shared_ptr<Runtime> rt = Runtime::create(
      RuntimeConfig::Builder(kTestRTConfigBuilder)
          .withES6Proxy(false)
          .withEnableHermesInternal(false)
          .build());

  hermes::hbc::CompileFlags flags;
  auto res = rt->run("Math.abs(-1)", "", flags);
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  ASSERT_TRUE(res->isNumber());
  EXPECT_EQ(1, res->getNumber());

  struct : public Locals {
    PinnedValue<JSObject> intern;
  } lv;
  LocalsRAII lraii{*rt, &lv};
  auto internRes = JSObject::getNamed_RJS(
      rt->getGlobal(),
      *rt,
      Predefined::getSymbolID(Predefined::HermesInternal));
  ASSERT_EQ(ExecutionStatus::RETURNED, internRes.getStatus());
  ASSERT_TRUE((*internRes)->isObject());
  lv.intern.castAndSetHermesValue<JSObject>(internRes->getHermesValue());
  EXPECT_TRUE(lv.intern->getClass(*rt)->isSingleOwner());
  EXPECT_FALSE(lv.intern->isExtensible(*rt));
}

} // namespace
