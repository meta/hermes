/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "hermes/VM/HiddenClass.h"

#include "hermes/VM/HiddenClass-inline.h"
#include "hermes/VM/HostModel.h"
#include "hermes/VM/JSCallableProxy.h"
#include "hermes/VM/JSProxy.h"
#include "hermes/VM/Runtime.h"

#include "VMRuntimeTestHelpers.h"

#include "gtest/gtest.h"

using namespace hermes::vm;

namespace {

using HiddenClassTest = LargeHeapRuntimeTestFixture;

TEST_F(HiddenClassTest, SmokeTest) {
  struct : public Locals {
    PinnedValue<SymbolID> aHnd;
    PinnedValue<SymbolID> bHnd;
    PinnedValue<SymbolID> cHnd;
    PinnedValue<SymbolID> dHnd;
    PinnedValue<HiddenClass> addRes;
    PinnedValue<HiddenClass> addRes2;
    PinnedValue<HiddenClass> addRes3;
    PinnedValue<HiddenClass> addRes4;
    PinnedValue<HiddenClass> addRes5;
    PinnedValue<HiddenClass> addRes6;
    PinnedValue<HiddenClass> addRes7;
    PinnedValue<HiddenClass> addRes8;
    PinnedValue<HiddenClass> addRes9;
    PinnedValue<HiddenClass> addRes10;
    PinnedValue<HiddenClass> xSlot;
    PinnedValue<HiddenClass> ySlot;
    PinnedValue<HiddenClass> zSlot;
    PinnedValue<HiddenClass> rootHnd;
    PinnedValue<HiddenClass> newClz;
    PinnedValue<HiddenClass> newClz2;
    PinnedValue<HiddenClass> y1;
    PinnedValue<HiddenClass> y2;
    PinnedValue<HiddenClass> y3;
    PinnedValue<HiddenClass> x1;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);

  runtime.collect("test");

  auto aHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"a"), lv.aHnd);
  auto bHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"b"), lv.bHnd);
  auto cHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"c"), lv.cHnd);
  auto dHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"d"), lv.dHnd);

  // We will simulate and verify the following property operations, starting
  // from the same root.
  /// x.a, x.b
  /// y.a, y.b
  /// x.c
  /// y.d
  /// read-only x.b
  /// z.a, z.b, z.c
  /// read-only z.b
  /// all-read-only y twice

  MutableHandle<HiddenClass> x{lv.xSlot};
  MutableHandle<HiddenClass> y{lv.ySlot};
  MutableHandle<HiddenClass> y1{lv.y1};
  MutableHandle<HiddenClass> y2{lv.y2};
  MutableHandle<HiddenClass> y3{lv.y3};
  MutableHandle<HiddenClass> z{lv.zSlot};

  lv.rootHnd = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  Handle<HiddenClass> rootHnd = lv.rootHnd;

  ASSERT_EQ(0u, rootHnd->getNumProperties());
  ASSERT_FALSE(rootHnd->isDictionary());
  ASSERT_TRUE(rootHnd->isKnownLeaf());
  ASSERT_FALSE(rootHnd->getObjectParentGCPtr());

  // x = {}
  x = *rootHnd;
  {
    // x.a
    auto addRes = addPropertyForTest(
        x,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    ASSERT_NE(*rootHnd, *addRes->first);
    x = *addRes->first;
  }
  {
    // x.b
    auto addRes = addPropertyForTest(
        x,
        runtime,
        *bHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes2);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(1u, addRes->second);
    ASSERT_NE(*x, *addRes->first);
    x = *addRes->first;
  }
  // y = {}
  y = *rootHnd;
  {
    // y.a
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes3);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    y = *addRes->first;
  }
  {
    // y.b
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *bHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes4);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(1u, addRes->second);
    y = *addRes->first;
    ASSERT_EQ(*x, *y);
  }
  {
    // x.c
    auto addRes = addPropertyForTest(
        x,
        runtime,
        *cHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes5);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(2u, addRes->second);
    ASSERT_NE(*x, *addRes->first);
    x = *addRes->first;
    ASSERT_EQ(3u, x->getNumProperties());
    ASSERT_FALSE(x->isDictionary());
    ASSERT_TRUE(x->isKnownLeaf());
  }
  {
    // y.d
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *dHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes6);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(2u, addRes->second);
    y = *addRes->first;
    ASSERT_NE(*x, *y);
    ASSERT_EQ(3u, y->getNumProperties());
    ASSERT_FALSE(y->isDictionary());
    ASSERT_TRUE(y->isKnownLeaf());
  }

  // Find all properties in x.
  NamedPropertyDescriptor desc;
  {
    auto found = HiddenClass::findProperty(x, runtime, *aHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(0u, desc.slot);
    found = HiddenClass::findProperty(x, runtime, *bHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(1u, desc.slot);
    found = HiddenClass::findProperty(x, runtime, *cHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(2u, desc.slot);
    found = HiddenClass::findProperty(x, runtime, *dHnd, desc);
    ASSERT_FALSE(found);
  }

  {
    // Read-only x.b
    auto found = HiddenClass::findProperty(x, runtime, *bHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(1u, desc.slot);
    ASSERT_TRUE(desc.flags.writable);

    desc.flags.writable = false;
    lv.newClz = HiddenClass::updateProperty(x, runtime, *found, desc.flags);
    Handle<HiddenClass> newClz = lv.newClz;
    ASSERT_NE(*x, *newClz);
    ASSERT_EQ(x->getNumProperties(), newClz->getNumProperties());
    x = *newClz;

    found = HiddenClass::findProperty(x, runtime, *bHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(1u, desc.slot);
    ASSERT_FALSE(desc.flags.writable);
  }

  // z = {}
  z = *rootHnd;
  {
    // z.a
    auto addRes = addPropertyForTest(
        z,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes7);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    z = *addRes->first;
  }
  {
    // z.b
    auto addRes = addPropertyForTest(
        z,
        runtime,
        *bHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes8);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(1u, addRes->second);
    z = *addRes->first;
  }
  {
    // z.c
    auto addRes = addPropertyForTest(
        z,
        runtime,
        *cHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes9);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(2u, addRes->second);
    z = *addRes->first;
  }

  {
    // Read-only z.b
    auto found = HiddenClass::findProperty(z, runtime, *bHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(1u, desc.slot);
    ASSERT_TRUE(desc.flags.writable);

    desc.flags.writable = false;
    lv.newClz2 = HiddenClass::updateProperty(z, runtime, *found, desc.flags);
    Handle<HiddenClass> newClz = lv.newClz2;
    ASSERT_NE(*z, *newClz);
    ASSERT_EQ(z->getNumProperties(), newClz->getNumProperties());
    z = *newClz;

    found = HiddenClass::findProperty(z, runtime, *bHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(1u, desc.slot);
    ASSERT_FALSE(desc.flags.writable);

    ASSERT_EQ(*x, *z);
  }

  lv.y1 = HiddenClass::freeze(y, runtime);
  lv.y2 = HiddenClass::freeze(y, runtime);
  ASSERT_EQ(*y1, *y2);
  lv.y3 = HiddenClass::freeze(y1, runtime);
  ASSERT_EQ(*y1, *y3);

  // Turn x into a dictionary by erasing x.a

  {
    auto found = HiddenClass::findProperty(x, runtime, *aHnd, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(0u, desc.slot);

    lv.x1 = HiddenClass::deleteProperty(x, runtime, *found);
    Handle<HiddenClass> x1 = lv.x1;
    ASSERT_NE(*x, *x1);
    ASSERT_FALSE(x->isDictionary());
    ASSERT_TRUE(x1->isDictionary());
    ASSERT_EQ(2u, x1->getNumProperties());

    found = HiddenClass::findProperty(x1, runtime, *aHnd, desc);
    ASSERT_FALSE(found);

    x = *x1;
  }

  {
    // x.a (again)
    auto addRes = addPropertyForTest(
        x,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes10);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    ASSERT_EQ(*x, *addRes->first);
    ASSERT_EQ(3u, x->getNumProperties());
  }
}

TEST_F(HiddenClassTest, AccessorsTest) {
  struct : public Locals {
    PinnedValue<SymbolID> aSym;
    PinnedValue<SymbolID> bSym;
    PinnedValue<SymbolID> cSym;
    PinnedValue<SymbolID> dSym;
    PinnedValue<HiddenClass> addRes;
    PinnedValue<HiddenClass> addRes2;
    PinnedValue<HiddenClass> addRes3;
    PinnedValue<HiddenClass> addRes4;
    PinnedValue<HiddenClass> addRes5;
    PinnedValue<HiddenClass> addRes6;
    PinnedValue<HiddenClass> addRes7;
    PinnedValue<HiddenClass> xSlot;
    PinnedValue<HiddenClass> ySlot;
    PinnedValue<HiddenClass> rootCls;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  runtime.collect("test");
  auto aSym = *getSymbolHandleForTest(runtime, createUTF16Ref(u"a"), lv.aSym);
  auto bSym = *getSymbolHandleForTest(runtime, createUTF16Ref(u"b"), lv.bSym);
  auto cSym = *getSymbolHandleForTest(runtime, createUTF16Ref(u"c"), lv.cSym);
  auto dSym = *getSymbolHandleForTest(runtime, createUTF16Ref(u"d"), lv.dSym);
  auto defaultFlags = PropertyFlags::defaultNewNamedPropertyFlags();
  auto accessorFlags = PropertyFlags::defaultNewNamedPropertyFlags();
  accessorFlags.accessor = true;

  // We will simulate and verify the following property operations, starting
  // from the same root.
  /// x.a, x.b, x.c accessor, x.d
  /// y.a accessor, y.b, delete y.a, y.c

  MutableHandle<HiddenClass> x{lv.xSlot};
  MutableHandle<HiddenClass> y{lv.ySlot};

  lv.rootCls = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  Handle<HiddenClass> rootCls = lv.rootCls;

  ASSERT_FALSE(rootCls->getMayHaveAccessor());

  // x = {}
  x = *rootCls;
  {
    // x.a
    auto addRes =
        addPropertyForTest(x, runtime, *aSym, defaultFlags, lv.addRes);
    x = *addRes->first;
    ASSERT_FALSE(x->getMayHaveAccessor());
  }
  {
    // x.b
    auto addRes =
        addPropertyForTest(x, runtime, *bSym, defaultFlags, lv.addRes2);
    x = *addRes->first;
    ASSERT_FALSE(x->getMayHaveAccessor());
  }
  {
    // x.c accessor
    auto addRes =
        addPropertyForTest(x, runtime, *cSym, accessorFlags, lv.addRes3);
    x = *addRes->first;
    ASSERT_TRUE(x->getMayHaveAccessor());
  }
  {
    // x.d
    auto addRes =
        addPropertyForTest(x, runtime, *dSym, defaultFlags, lv.addRes4);
    x = *addRes->first;
    // Since there may be an accessor in the chain, we must still return
    // true.
    ASSERT_TRUE(x->getMayHaveAccessor());
  }

  // y = {}
  y = *rootCls;
  {
    // y.a
    auto addRes =
        addPropertyForTest(y, runtime, *aSym, accessorFlags, lv.addRes5);
    y = *addRes->first;
    ASSERT_TRUE(y->getMayHaveAccessor());
  }
  {
    // y.b
    auto addRes =
        addPropertyForTest(y, runtime, *bSym, defaultFlags, lv.addRes6);
    y = *addRes->first;
    ASSERT_TRUE(y->getMayHaveAccessor());
  }
  {
    // delete y.a
    NamedPropertyDescriptor desc;
    auto found = HiddenClass::findProperty(y, runtime, *aSym, desc);
    ASSERT_TRUE(found);
    ASSERT_EQ(0u, desc.slot);
    y = HiddenClass::deleteProperty(y, runtime, *found);
    ASSERT_TRUE(y->getMayHaveAccessor());
  }
  {
    // y.d
    auto addRes =
        addPropertyForTest(y, runtime, *cSym, defaultFlags, lv.addRes7);
    y = *addRes->first;
    // Since there may still be an accessor in the chain, we must still return
    // true.
    ASSERT_TRUE(y->getMayHaveAccessor());
  }
}

/// findPropertyNoAlloc() on classes without a property map, below a flags
/// transition of the property looked up: the slot must come from the class
/// that added the property, the flags from the newest flags transition.
TEST_F(HiddenClassTest, FindPropertyNoAllocFlagsTransitionTest) {
  struct : public Locals {
    PinnedValue<SymbolID> aHnd;
    PinnedValue<SymbolID> bHnd;
    PinnedValue<SymbolID> cHnd;
    PinnedValue<SymbolID> dHnd;
    PinnedValue<SymbolID> eHnd;
    PinnedValue<HiddenClass> clazzSlot;
    PinnedValue<HiddenClass> cClass;
    PinnedValue<HiddenClass> flagsClass;
    PinnedValue<HiddenClass> dClass;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);

  auto aHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"a"), lv.aHnd);
  auto bHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"b"), lv.bHnd);
  auto cHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"c"), lv.cHnd);
  auto dHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"d"), lv.dHnd);
  auto eHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"e"), lv.eHnd);

  MutableHandle<HiddenClass> clazz{lv.clazzSlot};
  clazz = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  auto add = [this, &clazz](Handle<SymbolID> name) {
    auto addRes = addPropertyForTest(
        clazz,
        runtime,
        *name,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        clazz);
    ASSERT_RETURNED(addRes);
  };
  // Make the existing property \p name non-writable, then non-enumerable:
  // two flags transitions.
  auto update = [this, &clazz](Handle<SymbolID> name) {
    NamedPropertyDescriptor desc;
    auto found = HiddenClass::findProperty(clazz, runtime, *name, desc);
    ASSERT_TRUE(found);
    desc.flags.writable = false;
    clazz =
        HiddenClass::updateProperty(clazz, runtime, *found, desc.flags).get();
    found = HiddenClass::findProperty(clazz, runtime, *name, desc);
    ASSERT_TRUE(found);
    desc.flags.enumerable = false;
    clazz =
        HiddenClass::updateProperty(clazz, runtime, *found, desc.flags).get();
  };

  // {a, b, c}, then b's flags change twice. b keeps slot 1, while the
  // transition classes for b have three properties.
  add(aHnd);
  add(bHnd);
  add(cHnd);
  lv.cClass = *clazz;
  Handle<HiddenClass> cClass = lv.cClass;
  update(bHnd);
  lv.flagsClass = *clazz;
  Handle<HiddenClass> flagsClass = lv.flagsClass;
  // Adding d moves the map from flagsClass to the new class, and adding e
  // moves it on again, so neither flagsClass nor dClass has a map.
  add(dHnd);
  lv.dClass = *clazz;
  Handle<HiddenClass> dClass = lv.dClass;
  add(eHnd);

  for (Handle<HiddenClass> start : {flagsClass, dClass}) {
    auto desc = HiddenClass::findPropertyNoAlloc(*start, runtime, *bHnd);
    ASSERT_TRUE(desc.hasValue());
    EXPECT_EQ(1u, desc->slot);
    EXPECT_FALSE(desc->flags.writable);
    EXPECT_FALSE(desc->flags.enumerable);
    EXPECT_FALSE(desc->flags.flagsTransition);
  }
  // findProperty() rebuilds a map on cClass, which predates the flags
  // transitions. The walk from flagsClass then takes b's slot from that map,
  // and the newest flags must still replace the map's stale ones.
  {
    NamedPropertyDescriptor cDesc;
    ASSERT_TRUE(HiddenClass::findProperty(cClass, runtime, *bHnd, cDesc));
    ASSERT_TRUE(cDesc.flags.writable);
    auto desc = HiddenClass::findPropertyNoAlloc(*flagsClass, runtime, *bHnd);
    ASSERT_TRUE(desc.hasValue());
    EXPECT_EQ(1u, desc->slot);
    EXPECT_FALSE(desc->flags.writable);
    EXPECT_FALSE(desc->flags.enumerable);
    EXPECT_FALSE(desc->flags.flagsTransition);
  }
  // A property added below the flags transitions is unaffected.
  auto dDesc = HiddenClass::findPropertyNoAlloc(*dClass, runtime, *dHnd);
  ASSERT_TRUE(dDesc.hasValue());
  EXPECT_EQ(3u, dDesc->slot);
}

TEST_F(HiddenClassTest, UpdatePropertyFlagsWithoutTransitionsTest) {
  struct : public Locals {
    PinnedValue<SymbolID> aHnd;
    PinnedValue<SymbolID> bHnd;
    PinnedValue<SymbolID> cHnd;
    PinnedValue<SymbolID> dHnd;
    PinnedValue<HiddenClass> addRes;
    PinnedValue<HiddenClass> addRes2;
    PinnedValue<HiddenClass> addRes3;
    PinnedValue<HiddenClass> addRes4;
    PinnedValue<HiddenClass> ySlot;
    PinnedValue<HiddenClass> yClone;
    PinnedValue<HiddenClass> y3;
    PinnedValue<HiddenClass> y4;
    PinnedValue<HiddenClass> partlyFrozenSingleton;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  runtime.collect("test");

  auto aHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"a"), lv.aHnd);
  auto bHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"b"), lv.bHnd);
  auto cHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"c"), lv.cHnd);
  auto dHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"d"), lv.dHnd);

  // Add y.a, y.b, y.c
  lv.ySlot = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  MutableHandle<HiddenClass> y{lv.ySlot};
  {
    // y.a
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    y = *addRes->first;
  }
  {
    // y.b
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *bHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes2);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(1u, addRes->second);
    y = *addRes->first;
  }
  {
    // y.c
    auto addRes = addPropertyForTest(
        y,
        runtime,
        *cHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes3);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(2u, addRes->second);
    y = *addRes->first;
  }

  NamedPropertyDescriptor desc;

  PropertyFlags clearFlags;
  clearFlags.writable = 1;
  clearFlags.configurable = 1;
  PropertyFlags setFlags;

  ASSERT_FALSE(y->isDictionary());
  // y is not a dictionary so we will get a new hidden class.
  lv.yClone = HiddenClass::updatePropertyFlagsWithoutTransitions(
      y, runtime, clearFlags, setFlags, llvh::None);
  Handle<HiddenClass> yClone = lv.yClone;
  ASSERT_NE(*y, *yClone);
  ASSERT_EQ(y->getNumProperties(), yClone->getNumProperties());
  ASSERT_TRUE(yClone->isDictionary());
  // Check each property
  auto found = HiddenClass::findProperty(yClone, runtime, *aHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(0u, desc.slot);
  ASSERT_FALSE(desc.flags.writable);
  ASSERT_FALSE(desc.flags.configurable);

  found = HiddenClass::findProperty(yClone, runtime, *bHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(1u, desc.slot);
  ASSERT_FALSE(desc.flags.writable);
  ASSERT_FALSE(desc.flags.configurable);

  found = HiddenClass::findProperty(yClone, runtime, *cHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(2u, desc.slot);
  ASSERT_FALSE(desc.flags.writable);
  ASSERT_FALSE(desc.flags.configurable);

  // Turn y into a dictionary y3 by deleting y.a
  found = HiddenClass::findProperty(y, runtime, *aHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(0u, desc.slot);

  lv.y3 = HiddenClass::deleteProperty(y, runtime, *found);
  Handle<HiddenClass> y3 = lv.y3;
  ASSERT_NE(*y, *y3);
  ASSERT_TRUE(y3->isDictionary());
  ASSERT_EQ(2u, y3->getNumProperties());
  // We should not create a new hidden class in this case.
  lv.y4 = HiddenClass::updatePropertyFlagsWithoutTransitions(
      y3, runtime, clearFlags, setFlags, llvh::None);
  Handle<HiddenClass> y4 = lv.y4;
  ASSERT_EQ(*y4, *y3);

  // Only freeze y.a and y.c
  std::vector<SymbolID> propsToFreeze;
  propsToFreeze.push_back(*aHnd);
  propsToFreeze.push_back(*cHnd);
  propsToFreeze.push_back(*dHnd); // This is not in the map yet.
  // Freeze while only create a singleton hidden class.
  lv.partlyFrozenSingleton = HiddenClass::updatePropertyFlagsWithoutTransitions(
      y,
      runtime,
      clearFlags,
      setFlags,
      llvh::ArrayRef<SymbolID>(propsToFreeze));
  Handle<HiddenClass> partlyFrozenSingleton = lv.partlyFrozenSingleton;

  ASSERT_NE(*y, *partlyFrozenSingleton);
  ASSERT_EQ(y->getNumProperties(), partlyFrozenSingleton->getNumProperties());
  ASSERT_TRUE(partlyFrozenSingleton->isDictionary());
  // Check each property
  found =
      HiddenClass::findProperty(partlyFrozenSingleton, runtime, *aHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(0u, desc.slot);
  ASSERT_FALSE(desc.flags.writable);
  ASSERT_FALSE(desc.flags.configurable);

  found =
      HiddenClass::findProperty(partlyFrozenSingleton, runtime, *bHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(1u, desc.slot);
  ASSERT_TRUE(desc.flags.writable);
  ASSERT_TRUE(desc.flags.configurable);

  found =
      HiddenClass::findProperty(partlyFrozenSingleton, runtime, *cHnd, desc);
  ASSERT_TRUE(found);
  ASSERT_EQ(2u, desc.slot);
  ASSERT_FALSE(desc.flags.writable);
  ASSERT_FALSE(desc.flags.configurable);

  // We can still add another property to it.
  auto addRes = addPropertyForTest(
      partlyFrozenSingleton,
      runtime,
      *dHnd,
      PropertyFlags::defaultNewNamedPropertyFlags(),
      lv.addRes4);
  ASSERT_RETURNED(addRes);
  ASSERT_EQ(3u, addRes->second);
  ASSERT_EQ(*addRes->first, *partlyFrozenSingleton);
  ASSERT_EQ(addRes->first->getNumProperties(), 4);
}

TEST_F(HiddenClassTest, ForEachProperty) {
  struct : public Locals {
    PinnedValue<SymbolID> aHnd;
    PinnedValue<SymbolID> bHnd;
    PinnedValue<HiddenClass> addRes;
    PinnedValue<HiddenClass> addRes2;
    PinnedValue<HiddenClass> clazzSlot;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  lv.clazzSlot = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  MutableHandle<HiddenClass> clazz{lv.clazzSlot};

  auto aHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"a"), lv.aHnd);
  auto bHnd = *getSymbolHandleForTest(runtime, createUTF16Ref(u"b"), lv.bHnd);

  {
    // clazz.a
    auto addRes = addPropertyForTest(
        clazz,
        runtime,
        *aHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(0u, addRes->second);
    clazz = *addRes->first;
  }
  {
    // clazz.b
    auto addRes = addPropertyForTest(
        clazz,
        runtime,
        *bHnd,
        PropertyFlags::defaultNewNamedPropertyFlags(),
        lv.addRes2);
    ASSERT_RETURNED(addRes);
    ASSERT_EQ(1u, addRes->second);
    clazz = *addRes->first;
  }

  std::vector<std::pair<SymbolID, NamedPropertyDescriptor>> expectedProperties{
      {aHnd.get(),
       NamedPropertyDescriptor{
           PropertyFlags::defaultNewNamedPropertyFlags(), 0}},
      {bHnd.get(),
       NamedPropertyDescriptor{
           PropertyFlags::defaultNewNamedPropertyFlags(), 1}}};

  std::vector<std::pair<SymbolID, NamedPropertyDescriptor>> properties;
  HiddenClass::forEachProperty(
      clazz, runtime, [&properties](SymbolID id, NamedPropertyDescriptor desc) {
        properties.emplace_back(id, desc);
      });
  EXPECT_EQ(expectedProperties, properties);

  std::vector<std::pair<SymbolID, NamedPropertyDescriptor>> propertiesNoAlloc;
  HiddenClass::forEachPropertyNoAlloc(
      clazz.get(),
      runtime,
      [&propertiesNoAlloc](SymbolID id, NamedPropertyDescriptor desc) {
        propertiesNoAlloc.emplace_back(id, desc);
      });
  EXPECT_EQ(expectedProperties, propertiesNoAlloc);
}

TEST_F(HiddenClassTest, TypedObjectTest) {
  struct : public Locals {
    PinnedValue<SymbolID> aHnd;
    PinnedValue<HiddenClass> hc;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  Handle<SymbolID> aHnd =
      *getSymbolHandleForTest(runtime, createASCIIRef("a"), lv.aHnd);

  lv.hc = vmcast<HiddenClass>(HiddenClass::createForTypedObject(
      runtime, Runtime::makeNullHandle<JSObject>(), 2));
  // Shouldn't do anything, the rest of the test should run.
  lv.hc->clearPropertyMap(runtime.getHeap());

  EXPECT_FALSE(lv.hc->isDictionary());
  EXPECT_EQ(0, lv.hc->getNumProperties());

  HiddenClass::addNewTypedPrivateProperty(lv.hc, runtime);
  EXPECT_EQ(1, lv.hc->getNumProperties());

  {
    // Ensure there's nothing in the property map.
    uint32_t count = 0;
    HiddenClass::forEachProperty(
        lv.hc, runtime, [&count](SymbolID, NamedPropertyDescriptor) {
          ++count;
        });
    EXPECT_EQ(0, count);
  }

  HiddenClass::addNewTypedPublicProperty(
      lv.hc, runtime, *aHnd, /* propertiesEnumerable */ true);
  EXPECT_EQ(2, lv.hc->getNumProperties());
  {
    // Ensure there's just one symbol.
    uint32_t count = 0;
    HiddenClass::forEachProperty(
        lv.hc,
        runtime,
        [&count, &aHnd](SymbolID name, NamedPropertyDescriptor desc) {
          EXPECT_EQ(name, *aHnd);
          EXPECT_TRUE(desc.flags.enumerable);
          EXPECT_FALSE(desc.flags.writable);
          EXPECT_FALSE(desc.flags.configurable);
          ++count;
        });
    EXPECT_EQ(1, count);
  }

  // Make sure we can find the property.
  {
    NamedPropertyDescriptor desc;
    auto pos = HiddenClass::findProperty(
        createPseudoHandle(*lv.hc), runtime, *aHnd, desc);
    EXPECT_TRUE(pos.hasValue());
  }
}

TEST_F(HiddenClassTest, ObjectParentTest) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
    PinnedValue<JSObject> obj1;
    PinnedValue<JSObject> tmp;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.clazz = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  EXPECT_TRUE(lv.clazz->getObjectParent(runtime) == nullptr);

  lv.obj1 = JSObject::create(runtime);
  lv.clazz = HiddenClass::updateObjectParent(
      lv.clazz, runtime, createPseudoHandle(*lv.obj1));
  EXPECT_TRUE(lv.clazz->getObjectParent(runtime) == *lv.obj1);

  lv.clazz = HiddenClass::updateObjectParent(
      lv.clazz, runtime, createPseudoHandle<JSObject>(nullptr));
  EXPECT_TRUE(lv.clazz->getObjectParent(runtime) == nullptr);

  for (size_t i = 0; i < 10; ++i) {
    lv.tmp = JSObject::create(runtime);
    lv.clazz = HiddenClass::updateObjectParent(
        lv.clazz, runtime, createPseudoHandle(*lv.tmp));
  }

  EXPECT_TRUE(lv.clazz->isDictionary());
}

TEST_F(HiddenClassTest, ObjectParentTransitionReuseTest) {
  struct : public Locals {
    PinnedValue<HiddenClass> root;
    PinnedValue<HiddenClass> first;
    PinnedValue<HiddenClass> firstNull;
    PinnedValue<HiddenClass> second;
    PinnedValue<JSObject> obj1;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.root = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  lv.obj1 = JSObject::create(runtime);

  // Repeating the same transition must hit parentTransitionMap_ and hand back
  // the same class, otherwise every parent change would invalidate the
  // property caches.
  lv.first = HiddenClass::updateObjectParent(
      lv.root, runtime, createPseudoHandle(*lv.obj1));
  lv.second = HiddenClass::updateObjectParent(
      lv.root, runtime, createPseudoHandle(*lv.obj1));
  EXPECT_EQ(*lv.first, *lv.second);

  // Same for the null parent.
  lv.firstNull = HiddenClass::updateObjectParent(
      lv.first, runtime, createPseudoHandle<JSObject>(nullptr));
  lv.second = HiddenClass::updateObjectParent(
      lv.first, runtime, createPseudoHandle<JSObject>(nullptr));
  EXPECT_EQ(*lv.firstNull, *lv.second);
  EXPECT_TRUE(lv.firstNull->getObjectParent(runtime) == nullptr);
}

TEST_F(HiddenClassTest, ObjectParentTransitionCycleIsCollectedTest) {
  struct : public Locals {
    PinnedValue<HiddenClass> root;
    PinnedValue<HiddenClass> child;
    PinnedValue<JSObject> proto;
    PinnedValue<JSObject> instance;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  lv.root = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  lv.proto = JSObject::create(runtime);
  lv.child = HiddenClass::updateObjectParent(
      lv.root, runtime, createPseudoHandle(*lv.proto));
  lv.instance = JSObject::create(runtime, lv.proto, lv.child);

  ASSERT_NE(
      JSObject::putNamed_RJS(
          lv.proto,
          runtime,
          Predefined::getSymbolID(Predefined::length),
          lv.instance),
      ExecutionStatus::EXCEPTION);

  WeakRef<HiddenClass> weakChild{runtime, lv.child};
  WeakRef<JSObject> weakProto{runtime, lv.proto};
  lv.child = nullptr;
  lv.proto = nullptr;
  lv.instance = JSObject::create(runtime);
  lv.instance = nullptr;
  runtime.collect("test");

  EXPECT_FALSE(weakChild.isValid());
  EXPECT_FALSE(weakProto.isValid());
  weakChild.releaseSlot();
  weakProto.releaseSlot();
}

/// The cached lazy class of each realm function prototype must be the
/// parent transition of lazyObjectClass_ stored in its parentTransitionMap_,
/// not a separate class with the same parent, before and after a collection.
TEST_F(HiddenClassTest, LazyFunctionClassMatchesParentTransitionTest) {
  struct : public Locals {
    PinnedValue<JSObject> proto;
    PinnedValue<HiddenClass> cached;
    PinnedValue<HiddenClass> viaMap;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  // Check that the lazy class for lv.proto is the parent transition of
  // lazyObjectClass_ to lv.proto and is the class held in \p classField.
  auto check = [&](const char *name,
                   const PinnedValue<HiddenClass> &classField) {
    SCOPED_TRACE(name);
    lv.cached = *runtime.getLazyHiddenClassForPrototype(*lv.proto);
    lv.viaMap = HiddenClass::updateObjectParent(
        Handle<HiddenClass>::vmcast(&runtime.lazyObjectClass_),
        runtime,
        createPseudoHandle(*lv.proto));
    EXPECT_EQ(*lv.cached, *lv.viaMap);
    EXPECT_EQ(*lv.cached, classField.get());
    EXPECT_EQ(lv.cached->getObjectParent(runtime), *lv.proto);
  };
  // Check all three prototypes, reading them from the Runtime each time.
  auto checkAll = [&]() {
    lv.proto = *runtime.functionPrototype;
    check("Function.prototype", runtime.lazyFunctionClass_);
    lv.proto = *runtime.generatorFunctionPrototype;
    check("%GeneratorFunction.prototype%", runtime.lazyGeneratorFunctionClass_);
    lv.proto = *runtime.asyncFunctionPrototype;
    check("%AsyncFunction.prototype%", runtime.lazyAsyncFunctionClass_);
  };

  checkAll();
  runtime.collect("test");
  checkAll();
}

/// Store the symbol "p<i>" in \p out.
/// \return a handle viewing \p out.
static Handle<SymbolID>
makePropName(Runtime &runtime, unsigned i, MutableHandle<SymbolID> out) {
  std::string name = "p" + std::to_string(i);
  return *getSymbolHandleForTest(runtime, createASCIIRef(name.c_str()), out);
}

/// Add the property "p<i>" with flags \p flags to \p clazz, and store the
/// resulting class back in it.
/// \return the slot of the new property.
static SlotIndex addNumbered(
    Runtime &runtime,
    MutableHandle<HiddenClass> clazz,
    unsigned i,
    PropertyFlags flags = PropertyFlags::defaultNewNamedPropertyFlags()) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  makePropName(runtime, i, lv.name);
  auto res = addPropertyForTest(clazz, runtime, *lv.name, flags, clazz);
  EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  return res->second;
}

/// Store in \p out an ordinary class with properties p0..p(n-1) in slots
/// 0..n-1, reached from a new root.
static void
makeOrdinary(Runtime &runtime, unsigned n, MutableHandle<HiddenClass> out) {
  out = HiddenClass::createRoot(
      runtime, Runtime::makeNullHandle<JSObject>(), ClassFlags{});
  for (unsigned i = 0; i < n; ++i)
    EXPECT_EQ(i, addNumbered(runtime, out, i));
}

/// Store in \p out a single-owner class with properties p0..p(n-1) in slots
/// 0..n-1 and a property map of capacity \p capacity.
/// \return a handle viewing \p out.
static Handle<HiddenClass> makeSingleOwner(
    Runtime &runtime,
    unsigned n,
    unsigned capacity,
    MutableHandle<HiddenClass> out) {
  makeOrdinary(runtime, n, out);
  out = HiddenClass::copyToPresizedDictionary(out, runtime, capacity);
  out->publishAsSingleOwner();
  return out;
}

/// Look up the property "p<i>" of \p clazz.
/// \return its descriptor, or None if it doesn't exist.
static llvh::Optional<NamedPropertyDescriptor>
findNumbered(Runtime &runtime, Handle<HiddenClass> clazz, unsigned i) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  makePropName(runtime, i, lv.name);
  NamedPropertyDescriptor desc;
  if (!HiddenClass::findProperty(
          createPseudoHandle(*clazz), runtime, *lv.name, desc))
    return llvh::None;
  return desc;
}

/// Set the flags of the existing property "p<i>" of \p clazz to \p flags.
/// \return the resulting class.
static PseudoHandle<HiddenClass> updateNumbered(
    Runtime &runtime,
    Handle<HiddenClass> clazz,
    unsigned i,
    PropertyFlags flags) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  makePropName(runtime, i, lv.name);
  NamedPropertyDescriptor desc;
  auto pos = HiddenClass::findProperty(
      createPseudoHandle(*clazz), runtime, *lv.name, desc);
  EXPECT_TRUE(pos.hasValue());
  return HiddenClass::updateProperty(clazz, runtime, *pos, flags);
}

/// Delete the existing property "p<i>" of \p clazz.
/// \return the resulting class.
static PseudoHandle<HiddenClass>
deleteNumbered(Runtime &runtime, Handle<HiddenClass> clazz, unsigned i) {
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  makePropName(runtime, i, lv.name);
  NamedPropertyDescriptor desc;
  auto pos = HiddenClass::findProperty(
      createPseudoHandle(*clazz), runtime, *lv.name, desc);
  EXPECT_TRUE(pos.hasValue());
  return HiddenClass::deleteProperty(clazz, runtime, *pos);
}

/// Check that the properties of \p clazz are p0..p(n-1), enumerated in that
/// order and each in the slot of its number.
static void
expectNumberedInOrder(Runtime &runtime, Handle<HiddenClass> clazz, unsigned n) {
  std::vector<std::pair<SymbolID, SlotIndex>> actual;
  HiddenClass::forEachProperty(
      clazz, runtime, [&actual](SymbolID id, NamedPropertyDescriptor desc) {
        actual.emplace_back(id, desc.slot);
      });
  struct : public Locals {
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  EXPECT_EQ(n, clazz->getNumProperties());
  ASSERT_EQ(n, actual.size());
  for (unsigned i = 0; i < n; ++i) {
    EXPECT_EQ(*makePropName(runtime, i, lv.name), actual[i].first);
    EXPECT_EQ(i, actual[i].second);
  }
}

/// Publishing a presized copy gives a class with only the single-owner flag,
/// and the class it was copied from stays usable. Fails if the copy steals
/// the source's map or if publishing leaves a dictionary flag.
TEST_F(HiddenClassTest, SingleOwnerPublish) {
  struct : public Locals {
    PinnedValue<HiddenClass> source;
    PinnedValue<HiddenClass> so;
    PinnedValue<DictPropertyMap> sourceMap;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeOrdinary(runtime, 3, lv.source);
  // Adds alone don't build a map. A lookup does.
  ASSERT_TRUE(findNumbered(runtime, lv.source, 1).hasValue());
  lv.sourceMap = lv.source->getPropertyMapForTest(runtime);
  ASSERT_NE(nullptr, *lv.sourceMap);

  lv.so = HiddenClass::copyToPresizedDictionary(lv.source, runtime, 5);
  EXPECT_TRUE(lv.so->isDictionary());
  EXPECT_FALSE(lv.so->isDictionaryNoCache());
  EXPECT_FALSE(lv.so->isSingleOwner());

  lv.so->publishAsSingleOwner();
  EXPECT_FALSE(lv.so->isDictionary());
  EXPECT_FALSE(lv.so->isDictionaryNoCache());
  EXPECT_TRUE(lv.so->isSingleOwner());
  ASSERT_NE(nullptr, lv.so->getPropertyMapForTest(runtime));
  EXPECT_EQ(5u, lv.so->getPropertyMapForTest(runtime)->getCapacityForTest());
  expectNumberedInOrder(runtime, lv.so, 3);

  EXPECT_NE(*lv.source, *lv.so);
  EXPECT_FALSE(lv.source->isSingleOwner());
  EXPECT_EQ(*lv.sourceMap, lv.source->getPropertyMapForTest(runtime));
  auto desc = findNumbered(runtime, lv.source, 1);
  ASSERT_TRUE(desc.hasValue());
  EXPECT_EQ(1u, desc->slot);
}

/// A presized map can always take an add. Fails if the map is created with
/// capacity zero, which doubling cannot grow.
TEST_F(HiddenClassTest, PresizedDictionaryMinimumCapacity) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 0, 0, lv.clazz);
  DictPropertyMap::size_type defaultCapacity =
      DictPropertyMap::DEFAULT_CAPACITY;
  ASSERT_EQ(
      defaultCapacity,
      lv.clazz->getPropertyMapForTest(runtime)->getCapacityForTest());

  EXPECT_EQ(0u, addNumbered(runtime, lv.clazz, 0));
  expectNumberedInOrder(runtime, lv.clazz, 1);
  EXPECT_TRUE(findNumbered(runtime, lv.clazz, 0).hasValue());
}

/// Making a dictionary cacheable changes only that. Fails if the no-cache
/// flag survives or the class stops being a dictionary.
TEST_F(HiddenClassTest, MakeDictionaryCacheable) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeOrdinary(runtime, 3, lv.clazz);
  lv.clazz = HiddenClass::copyToPresizedDictionary(lv.clazz, runtime, 3);
  // Deleting from a cacheable dictionary makes it non-cacheable.
  lv.clazz = deleteNumbered(runtime, lv.clazz, 2);
  ASSERT_TRUE(lv.clazz->isDictionaryNoCache());

  lv.clazz->makeDictionaryCacheable();
  EXPECT_TRUE(lv.clazz->isDictionary());
  EXPECT_FALSE(lv.clazz->isDictionaryNoCache());
  EXPECT_FALSE(lv.clazz->isSingleOwner());
  expectNumberedInOrder(runtime, lv.clazz, 2);
}

/// Adding a property replaces the class and moves its map. Fails if the add
/// changes the class in place.
TEST_F(HiddenClassTest, SingleOwnerAdd) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
    PinnedValue<DictPropertyMap> map;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 4, lv.so);
  lv.map = lv.so->getPropertyMapForTest(runtime);

  lv.res = *lv.so;
  EXPECT_EQ(3u, addNumbered(runtime, lv.res, 3));
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isSingleOwner());
  EXPECT_FALSE(lv.res->isDictionary());
  // The capacity is 4, so the map did not have to be reallocated.
  EXPECT_EQ(*lv.map, lv.res->getPropertyMapForTest(runtime));
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  EXPECT_EQ(3u, lv.so->getNumProperties());
  expectNumberedInOrder(runtime, lv.res, 4);
}

/// An add to a class whose map is full grows the map before the class is
/// replaced, both below 64 properties and at 64, where the result is a
/// dictionary. Fails if the grown map is lost or gets another capacity. If the
/// map grows only after it has moved to the replacement, a build with
/// assertions does not fail an expectation but aborts here, because that part
/// of the add runs under a NoAllocScope.
TEST_F(HiddenClassTest, SingleOwnerAddGrowsMapFirst) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  for (unsigned n : {4u, +HiddenClass::kDictionaryThreshold}) {
    SCOPED_TRACE(n);
    makeSingleOwner(runtime, n, n, lv.so);
    ASSERT_EQ(n, lv.so->getPropertyMapForTest(runtime)->getCapacityForTest());

    lv.res = *lv.so;
    EXPECT_EQ(n, addNumbered(runtime, lv.res, n));
    EXPECT_NE(*lv.so, *lv.res);
    EXPECT_EQ(n < HiddenClass::kDictionaryThreshold, lv.res->isSingleOwner());
    EXPECT_EQ(n == HiddenClass::kDictionaryThreshold, lv.res->isDictionary());
    ASSERT_NE(nullptr, lv.res->getPropertyMapForTest(runtime));
    EXPECT_EQ(
        2 * n, lv.res->getPropertyMapForTest(runtime)->getCapacityForTest());
    EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
    expectNumberedInOrder(runtime, lv.res, n + 1);
  }
}

/// An add at 64 properties gives a dictionary, and takes the free slot.
/// Fails if the add uses the property count (64, in use) as the slot, or if
/// singleOwner is kept on a dictionary.
TEST_F(HiddenClassTest, SingleOwnerAddAtThreshold) {
  struct : public Locals {
    PinnedValue<HiddenClass> clazz;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  constexpr unsigned kCount = HiddenClass::kDictionaryThreshold + 1;

  makeOrdinary(runtime, 0, lv.clazz);
  lv.clazz = HiddenClass::copyToPresizedDictionary(lv.clazz, runtime, kCount);
  for (unsigned i = 0; i < kCount; ++i)
    ASSERT_EQ(i, addNumbered(runtime, lv.clazz, i));
  lv.clazz = deleteNumbered(runtime, lv.clazz, 0);
  lv.clazz->publishAsSingleOwner();
  ASSERT_EQ(+HiddenClass::kDictionaryThreshold, lv.clazz->getNumProperties());
  ASSERT_TRUE(lv.clazz->isSingleOwner());

  EXPECT_EQ(0u, addNumbered(runtime, lv.clazz, kCount));
  EXPECT_TRUE(lv.clazz->isDictionary());
  EXPECT_FALSE(lv.clazz->isDictionaryNoCache());
  EXPECT_FALSE(lv.clazz->isSingleOwner());
  EXPECT_EQ(kCount, lv.clazz->getNumProperties());
  auto last = findNumbered(runtime, lv.clazz, kCount - 1);
  ASSERT_TRUE(last.hasValue());
  EXPECT_EQ(kCount - 1, last->slot);
}

/// Deleting a property gives a cacheable dictionary. Fails if singleOwner is
/// kept on a dictionary.
TEST_F(HiddenClassTest, SingleOwnerDelete) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  lv.res = deleteNumbered(runtime, lv.so, 1);
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isDictionary());
  EXPECT_FALSE(lv.res->isDictionaryNoCache());
  EXPECT_FALSE(lv.res->isSingleOwner());
  EXPECT_EQ(2u, lv.res->getNumProperties());
  EXPECT_FALSE(findNumbered(runtime, lv.res, 1).hasValue());
  EXPECT_TRUE(findNumbered(runtime, lv.res, 2).hasValue());
}

/// Changing a property's flags replaces the class once; setting the same
/// flags does nothing. Fails if the change is made in place or if it takes
/// the step to a non-cacheable dictionary.
TEST_F(HiddenClassTest, SingleOwnerUpdateProperty) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
    PinnedValue<DictPropertyMap> map;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  lv.map = lv.so->getPropertyMapForTest(runtime);
  PropertyFlags flags = PropertyFlags::defaultNewNamedPropertyFlags();

  lv.res = updateNumbered(runtime, lv.so, 1, flags);
  EXPECT_EQ(*lv.so, *lv.res);
  EXPECT_EQ(*lv.map, lv.so->getPropertyMapForTest(runtime));

  flags.writable = 0;
  lv.res = updateNumbered(runtime, lv.so, 1, flags);
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isSingleOwner());
  EXPECT_FALSE(lv.res->isDictionary());
  EXPECT_EQ(*lv.map, lv.res->getPropertyMapForTest(runtime));
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  expectNumberedInOrder(runtime, lv.res, 3);
  EXPECT_EQ(flags, findNumbered(runtime, lv.res, 1)->flags);
  EXPECT_TRUE(findNumbered(runtime, lv.res, 0)->flags.writable);
}

/// Changing a class flag replaces the class; setting it again does nothing.
/// Fails if the flag is set in place, if the result is an ordinary child or
/// a dictionary, or if an unchanged flag replaces the class.
TEST_F(HiddenClassTest, SingleOwnerClassFlags) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> noExtend;
    PinnedValue<HiddenClass> epoch;
    PinnedValue<HiddenClass> again;
    PinnedValue<DictPropertyMap> map;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  lv.map = lv.so->getPropertyMapForTest(runtime);

  lv.noExtend = HiddenClass::markNoExtend(lv.so, runtime);
  EXPECT_NE(*lv.so, *lv.noExtend);
  EXPECT_TRUE(lv.noExtend->isSingleOwner());
  EXPECT_FALSE(lv.noExtend->isDictionary());
  EXPECT_FALSE(lv.noExtend->isExtensible());
  EXPECT_TRUE(lv.so->isExtensible());
  EXPECT_TRUE(lv.so->isKnownLeaf());
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  EXPECT_EQ(*lv.map, lv.noExtend->getPropertyMapForTest(runtime));
  lv.again = HiddenClass::markNoExtend(lv.noExtend, runtime);
  EXPECT_EQ(*lv.noExtend, *lv.again);

  lv.epoch = HiddenClass::markAsCachedUsingEpoch(lv.noExtend, runtime);
  EXPECT_NE(*lv.noExtend, *lv.epoch);
  EXPECT_TRUE(lv.epoch->isSingleOwner());
  EXPECT_FALSE(lv.epoch->isDictionary());
  EXPECT_TRUE(lv.epoch->getIsCachedUsingEpoch());
  EXPECT_FALSE(lv.epoch->isExtensible());
  EXPECT_FALSE(lv.noExtend->getIsCachedUsingEpoch());
  EXPECT_TRUE(lv.noExtend->isKnownLeaf());
  EXPECT_EQ(nullptr, lv.noExtend->getPropertyMapForTest(runtime));
  EXPECT_EQ(*lv.map, lv.epoch->getPropertyMapForTest(runtime));
  lv.again = HiddenClass::markAsCachedUsingEpoch(lv.epoch, runtime);
  EXPECT_EQ(*lv.epoch, *lv.again);
  expectNumberedInOrder(runtime, lv.epoch, 3);
}

/// The first three parent changes replace the class, the fourth gives a
/// cacheable dictionary. Fails if the change ignores the counter, is made in
/// place, or creates an ordinary child.
TEST_F(HiddenClassTest, SingleOwnerParentChange) {
  struct : public Locals {
    PinnedValue<HiddenClass> cur;
    PinnedValue<HiddenClass> res;
    PinnedValue<JSObject> parent;
    PinnedValue<DictPropertyMap> map;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.cur);
  lv.map = lv.cur->getPropertyMapForTest(runtime);
  for (unsigned i = 0; i < 4; ++i) {
    SCOPED_TRACE(i);
    lv.parent = JSObject::create(runtime);
    lv.res = HiddenClass::updateObjectParent(
        lv.cur, runtime, createPseudoHandle(*lv.parent));
    EXPECT_NE(*lv.cur, *lv.res);
    EXPECT_EQ(*lv.parent, lv.res->getObjectParent(runtime));
    EXPECT_NE(*lv.parent, lv.cur->getObjectParent(runtime));
    EXPECT_EQ(nullptr, lv.cur->getPropertyMapForTest(runtime));
    EXPECT_EQ(*lv.map, lv.res->getPropertyMapForTest(runtime));
    EXPECT_EQ(i < 3, lv.res->isSingleOwner());
    EXPECT_EQ(i == 3, lv.res->isDictionary());
    EXPECT_FALSE(lv.res->isDictionaryNoCache());
    lv.cur = *lv.res;
  }
  auto desc = findNumbered(runtime, lv.cur, 1);
  ASSERT_TRUE(desc.hasValue());
  EXPECT_EQ(1u, desc->slot);
  expectNumberedInOrder(runtime, lv.cur, 3);
}

/// Sealing replaces the class, changes every descriptor and sets the class
/// flags; sealing again does nothing. Fails if a descriptor stays
/// configurable, the result is not single-owner, or a transition is added to
/// the old class.
TEST_F(HiddenClassTest, SingleOwnerSeal) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
    PinnedValue<HiddenClass> again;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  lv.res = HiddenClass::seal(lv.so, runtime);
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isSingleOwner());
  EXPECT_FALSE(lv.res->isDictionary());
  EXPECT_TRUE(lv.res->isSealed());
  EXPECT_FALSE(lv.res->isFrozen());
  EXPECT_FALSE(lv.res->isExtensible());
  EXPECT_FALSE(lv.so->isSealed());
  EXPECT_TRUE(lv.so->isKnownLeaf());
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  expectNumberedInOrder(runtime, lv.res, 3);
  for (unsigned i = 0; i < 3; ++i) {
    SCOPED_TRACE(i);
    auto desc = findNumbered(runtime, lv.res, i);
    ASSERT_TRUE(desc.hasValue());
    EXPECT_FALSE(desc->flags.configurable);
    EXPECT_TRUE(desc->flags.writable);
    EXPECT_TRUE(desc->flags.enumerable);
  }

  lv.again = HiddenClass::seal(lv.res, runtime);
  EXPECT_EQ(*lv.res, *lv.again);
}

/// Freezing replaces the class, changes every descriptor and sets the class
/// flags; freezing again does nothing. Fails without a single-owner branch
/// in freeze, because the ordinary path adds a transition to the old class.
/// Also fails if an accessor's writable flag is changed.
TEST_F(HiddenClassTest, SingleOwnerFreeze) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
    PinnedValue<HiddenClass> again;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 2, 3, lv.so);
  PropertyFlags accessorFlags = PropertyFlags::defaultNewNamedPropertyFlags();
  accessorFlags.accessor = 1;
  ASSERT_EQ(2u, addNumbered(runtime, lv.so, 2, accessorFlags));
  ASSERT_TRUE(lv.so->isSingleOwner());

  lv.res = HiddenClass::freeze(lv.so, runtime);
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isSingleOwner());
  EXPECT_FALSE(lv.res->isDictionary());
  EXPECT_TRUE(lv.res->isSealed());
  EXPECT_TRUE(lv.res->isFrozen());
  EXPECT_FALSE(lv.res->isExtensible());
  EXPECT_TRUE(lv.res->getMayHaveAccessor());
  EXPECT_FALSE(lv.so->isFrozen());
  EXPECT_TRUE(lv.so->isKnownLeaf());
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  expectNumberedInOrder(runtime, lv.res, 3);
  for (unsigned i = 0; i < 3; ++i) {
    SCOPED_TRACE(i);
    auto desc = findNumbered(runtime, lv.res, i);
    ASSERT_TRUE(desc.hasValue());
    EXPECT_FALSE(desc->flags.configurable);
    EXPECT_EQ(i == 2, desc->flags.writable);
    EXPECT_EQ(i == 2, desc->flags.accessor);
    EXPECT_TRUE(desc->flags.enumerable);
  }

  lv.again = HiddenClass::freeze(lv.res, runtime);
  EXPECT_EQ(*lv.res, *lv.again);
}

#ifndef NDEBUG
/// Sealing allocates one cell, the replacement class. Two samples of the
/// allocation counter differ by that cell plus the second sample. Fails
/// without a single-owner branch in seal, because the ordinary path replaces
/// the class once per property and once for the class flags.
TEST_F(HiddenClassTest, SingleOwnerSealAllocatesOnce) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  uint64_t before = runtime.getHeap().nextObjectID();
  lv.res = HiddenClass::seal(lv.so, runtime);
  uint64_t after = runtime.getHeap().nextObjectID();
  EXPECT_EQ(2u, after - before);
  EXPECT_TRUE(lv.res->isSealed());
}

/// Same as SingleOwnerSealAllocatesOnce, for freeze.
TEST_F(HiddenClassTest, SingleOwnerFreezeAllocatesOnce) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  uint64_t before = runtime.getHeap().nextObjectID();
  lv.res = HiddenClass::freeze(lv.so, runtime);
  uint64_t after = runtime.getHeap().nextObjectID();
  EXPECT_EQ(2u, after - before);
  EXPECT_TRUE(lv.res->isFrozen());
}
#endif

/// Changing property flags in bulk gives a cacheable dictionary. Fails if
/// singleOwner is kept on a dictionary or a descriptor is not changed.
TEST_F(HiddenClassTest, SingleOwnerBulkFlags) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  PropertyFlags clearFlags;
  clearFlags.writable = 1;
  lv.res = HiddenClass::updatePropertyFlagsWithoutTransitions(
      lv.so, runtime, clearFlags, PropertyFlags{}, llvh::None);
  EXPECT_NE(*lv.so, *lv.res);
  EXPECT_TRUE(lv.res->isDictionary());
  EXPECT_FALSE(lv.res->isDictionaryNoCache());
  EXPECT_FALSE(lv.res->isSingleOwner());
  expectNumberedInOrder(runtime, lv.res, 3);
  for (unsigned i = 0; i < 3; ++i) {
    SCOPED_TRACE(i);
    auto desc = findNumbered(runtime, lv.res, i);
    ASSERT_TRUE(desc.hasValue());
    EXPECT_FALSE(desc->flags.writable);
    EXPECT_TRUE(desc->flags.configurable);
  }
}

/// MallocGC clears the property maps of classes that can rebuild them; a
/// single-owner class cannot. Fails if clearPropertyMap does not exempt it.
TEST_F(HiddenClassTest, SingleOwnerKeepsMapWhenCleared) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 3, lv.so);
  lv.so->clearPropertyMap(runtime.getHeap());
  EXPECT_NE(nullptr, lv.so->getPropertyMapForTest(runtime));
}

/// A replaced class that is still referred to survives a collection without
/// its map. Fails if the collector or a remaining accessor reads the map of
/// the dead class, or if the replacement loses a property.
TEST_F(HiddenClassTest, SingleOwnerReplacedClassAfterCollection) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> res;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 4, lv.so);
  lv.res = *lv.so;
  EXPECT_EQ(3u, addNumbered(runtime, lv.res, 3));
  ASSERT_NE(*lv.so, *lv.res);
  runtime.collect("test");

  EXPECT_EQ(3u, lv.so->getNumProperties());
  EXPECT_TRUE(lv.so->getFlags().singleOwner);
  EXPECT_EQ(nullptr, lv.so->getForInCache(runtime));
  EXPECT_EQ(nullptr, lv.so->getPropertyMapForTest(runtime));
  expectNumberedInOrder(runtime, lv.res, 4);
  for (unsigned i = 0; i < 4; ++i)
    EXPECT_TRUE(findNumbered(runtime, lv.res, i).hasValue());
}

#ifndef NDEBUG
/// Looking a property up in a replaced class is an error. Fails if a lookup
/// that does not allocate reports the property as missing instead: with
/// properties (both the walk and the lookup that tries the map first), and
/// without any, which the fast path answers from the property count alone.
/// Fails too if the lookup for assertions reports the property as missing, or
/// if the iteration that does not allocate reports no properties.
TEST_F(HiddenClassTest, SingleOwnerReplacedClassLookup) {
  struct : public Locals {
    PinnedValue<HiddenClass> so;
    PinnedValue<HiddenClass> empty;
    PinnedValue<HiddenClass> res;
    PinnedValue<SymbolID> name;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  makeSingleOwner(runtime, 3, 4, lv.so);
  lv.res = *lv.so;
  addNumbered(runtime, lv.res, 3);
  ASSERT_NE(*lv.so, *lv.res);
  makeSingleOwner(runtime, 0, 1, lv.empty);
  lv.res = *lv.empty;
  addNumbered(runtime, lv.res, 0);
  ASSERT_NE(*lv.empty, *lv.res);

  lv.name = Predefined::getSymbolID(Predefined::toString);
  NamedPropertyDescriptor desc;
  const char *message = "property lookup in a replaced single-owner class";
  EXPECT_DEATH_IF_SUPPORTED(
      { (void)HiddenClass::findPropertyNoAlloc(*lv.so, runtime, *lv.name); },
      message);
  EXPECT_DEATH_IF_SUPPORTED(
      {
        (void)HiddenClass::findOwnPropertyNoAlloc(
            *lv.so, runtime, *lv.name, desc);
      },
      message);
  EXPECT_DEATH_IF_SUPPORTED(
      {
        (void)HiddenClass::tryFindPropertyFast(
            *lv.empty, runtime, *lv.name, desc);
      },
      message);
  EXPECT_DEATH_IF_SUPPORTED(
      { (void)HiddenClass::debugIsPropertyDefined(*lv.so, runtime, *lv.name); },
      message);
  EXPECT_DEATH_IF_SUPPORTED(
      {
        HiddenClass::forEachPropertyNoAlloc(
            *lv.so, runtime, [](SymbolID, NamedPropertyDescriptor) {});
      },
      message);
}
#endif // !NDEBUG

} // namespace
