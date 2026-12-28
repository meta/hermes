/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "AdditionalSlots.h"
#include "VMRuntimeTestHelpers.h"
#include "gtest/gtest.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/JSError.h"
#include "hermes/VM/JSNativeFunctions.h"
#include "hermes/VM/JSTypedArray.h"

using namespace hermes::vm;

namespace {

using NativeFunctionTest = RuntimeTestFixture;

TEST(NativeFunctionNameTest, SmokeTest) {
  EXPECT_STREQ("print", getFunctionName(print));
  EXPECT_STREQ(
      "dataViewPrototypeGetInt8", getFunctionName(dataViewPrototypeGetInt8));
  EXPECT_STREQ(
      "dataViewPrototypeSetInt8", getFunctionName(dataViewPrototypeSetInt8));
  EXPECT_STREQ("ErrorConstructor", getFunctionName(ErrorConstructor));
  EXPECT_STREQ("Int16ArrayConstructor", getFunctionName(Int16ArrayConstructor));
}

/// A native function to create NativeFunctions from.
static CallResult<HermesValue> returnUndefined(void *, Runtime &) {
  return HermesValue::encodeUndefinedValue();
}

// getNameIfExists() does not allocate, so it cannot define the properties of
// a function that is still lazy. It must find the name all the same, and an
// inherited "displayName" keeps its precedence over it.
TEST_F(NativeFunctionTest, NameOfLazyFunction) {
  struct : public Locals {
    PinnedValue<SymbolID> nameID;
    PinnedValue<NativeFunction> fn;
    PinnedValue<NativeFunction> aliased;
    PinnedValue<JSObject> proto;
    PinnedValue<StringPrimitive> alias;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto nameID = *getSymbolHandleForTest(
      runtime, createUTF16Ref(u"lazyNativeName"), lv.nameID);

  lv.fn = NativeFunction::create(runtime, nullptr, returnUndefined, *nameID, 2);
  ASSERT_TRUE(lv.fn->isLazy(runtime));
  EXPECT_EQ("lazyNativeName", lv.fn->getNameIfExists(runtime));
  // Looking the name up defined nothing.
  EXPECT_TRUE(lv.fn->isLazy(runtime));

  // With the properties defined, the name comes from the property.
  JSObject::initializeLazyObject(runtime, lv.fn);
  ASSERT_FALSE(lv.fn->isLazy(runtime));
  EXPECT_EQ("lazyNativeName", lv.fn->getNameIfExists(runtime));

  // A prototype change leaves the function lazy.
  lv.aliased =
      NativeFunction::create(runtime, nullptr, returnUndefined, *nameID, 2);
  lv.proto = JSObject::create(
      runtime, Handle<JSObject>::vmcast(&runtime.functionPrototype));
  lv.alias = StringPrimitive::createNoThrow(runtime, "alias");
  ASSERT_TRUE(*JSObject::putNamed_RJS(
      lv.proto,
      runtime,
      Predefined::getSymbolID(Predefined::displayName),
      lv.alias));
  ASSERT_TRUE(*JSObject::setParent(*lv.aliased, runtime, *lv.proto));
  ASSERT_TRUE(lv.aliased->isLazy(runtime));
  EXPECT_EQ("alias", lv.aliased->getNameIfExists(runtime));
}
} // namespace
