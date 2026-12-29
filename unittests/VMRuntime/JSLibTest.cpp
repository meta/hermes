/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#include "VMRuntimeTestHelpers.h"

#include "hermes/BCGen/HBC/SimpleBytecodeBuilder.h"
#include "hermes/VM/JSDate.h"
#include "hermes/VM/JSLib/Sorting.h"
#include "hermes/VM/PropertyAccessor.h"
#include "hermes/VM/SmallXString.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <random>
#include <string>
#include <vector>

using namespace hermes::vm;
using namespace hermes::hbc;

namespace {

using JSLibTest = RuntimeTestFixture;

TEST_F(JSLibTest, globalObjectConstTest) {
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  GET_GLOBAL(NaN);
  EXPECT_TRUE(isSameValue(
      propRes->get(),
      HermesValue::encodeTrustedNumberValue(
          std::numeric_limits<double>::quiet_NaN())));

  GET_GLOBAL(Infinity);
  EXPECT_TRUE(isSameValue(
      propRes->get(),
      HermesValue::encodeTrustedNumberValue(
          std::numeric_limits<double>::infinity())));

  GET_GLOBAL(undefined);
  EXPECT_TRUE(isSameValue(propRes->get(), HermesValue::encodeUndefinedValue()));
}

TEST_F(JSLibTest, CreateObjectTest) {
  struct : public Locals {
    PinnedValue<Callable> objectCons;
    PinnedValue<JSObject> prototype;
    PinnedValue<JSObject> newObj;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};
  // Object constructor.
  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // Object.prototype.
  GET_VALUE(lv.objectCons, prototype);
  lv.prototype.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  // NativeConstructor take undefined `this`.
  auto crtRes = Callable::createThisForConstruct_RJS(
      lv.objectCons, runtime, lv.objectCons);
  // Call the constructor.
  ASSERT_RETURNED(crtRes.getStatus());
  EXPECT_TRUE(crtRes->getHermesValue().isUndefined());

  auto callRes = Callable::executeCall0(
      lv.objectCons, runtime, Runtime::getUndefinedValue(), true);
  ASSERT_RETURNED(callRes.getStatus());
  lv.newObj.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

  // Make sure the prototype is correct.
  ASSERT_EQ(lv.prototype.get(), lv.newObj->getParent(runtime));
}

/// Create a new Object instance, store it in \p out and return a handle to it.
static Handle<JSObject> createObject(
    Runtime &runtime,
    MutableHandle<JSObject> out) {
  struct : public Locals {
    PinnedValue<Callable> objectCons;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  // Object constructor.
  auto propRes = JSObject::getNamed_RJS(
      runtime.getGlobal(),
      runtime,
      Predefined::getSymbolID(Predefined::Object));
  assert(propRes == ExecutionStatus::RETURNED);
  lv.objectCons.castAndSetHermesValue<Callable>(propRes->getHermesValue());
  auto callRes = Callable::executeCall0(
      lv.objectCons, runtime, Runtime::getUndefinedValue(), true);
  assert(callRes == ExecutionStatus::RETURNED);
  out.castAndSetHermesValue<JSObject>(callRes->getHermesValue());
  return out;
}

TEST_F(JSLibTest, ObjectToStringTest) {
  struct : public Locals {
    PinnedValue<Callable> toStringFn;
    PinnedValue<JSObject> obj;
    PinnedValue<> num;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  // Check that "(new Object()).toString() is "[object Object]".
  auto obj = createObject(runtime, lv.obj);
  auto propRes = JSObject::getNamed_RJS(
      obj, runtime, Predefined::getSymbolID(Predefined::toString));
  ASSERT_RETURNED(propRes.getStatus());
  lv.toStringFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());
  EXPECT_CALLRESULT_STRING(
      "[object Object]",
      lv.toStringFn->executeCall0(lv.toStringFn, runtime, obj));

  // Check that Object.prototype.toString.call(10) is "[object Number]".
  lv.num = HermesValue::encodeTrustedNumberValue(10);
  EXPECT_CALLRESULT_STRING(
      "[object Number]",
      lv.toStringFn->executeCall0(lv.toStringFn, runtime, lv.num));

  // Check that toStringFn.call(toStringFn) is "[object Function]".
  EXPECT_CALLRESULT_STRING(
      "[object Function]",
      lv.toStringFn->executeCall0(lv.toStringFn, runtime, lv.toStringFn));

  // Check that Operations/toString does the right thing.
  EXPECT_STRINGPRIM(
      "[object Object]", toString_RJS(runtime, obj)->getHermesValue());
}

TEST_F(JSLibTest, ObjectSealTest) {
  struct : public Locals {
    PinnedValue<SymbolID> prop1ID;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> sealFn;
    PinnedValue<Callable> isSealedFn;
    PinnedValue<JSObject> obj;
    PinnedValue<> num;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};
  auto obj = createObject(runtime, lv.obj);

  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  ASSERT_RETURNED(
      (propRes = JSObject::getNamed_RJS(
           lv.objectCons, runtime, Predefined::getSymbolID(Predefined::seal)))
          .getStatus());
  lv.sealFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::isSealed)))
                      .getStatus());
  lv.isSealedFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // Create a property "obj.prop1".
  auto prop1ID =
      *getSymbolHandleForTest(runtime, createUTF16Ref(u"prop1"), lv.prop1ID);
  lv.num = HermesValue::encodeTrustedNumberValue(10);
  ASSERT_TRUE(
      JSObject::putNamed_RJS(obj, runtime, *prop1ID, lv.num) !=
      ExecutionStatus::EXCEPTION);

  // Make sure it is configurable.
  NamedPropertyDescriptor desc;
  ASSERT_TRUE(JSObject::getNamedDescriptorUnsafe(obj, runtime, *prop1ID, desc));
  ASSERT_TRUE(desc.flags.configurable);

  // Make sure it's not sealed.
  EXPECT_CALLRESULT_BOOL(
      FALSE,
      lv.isSealedFn->executeCall1(
          lv.isSealedFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));

  // obj.seal().
  ASSERT_RETURNED(lv.sealFn
                      ->executeCall1(
                          lv.sealFn,
                          runtime,
                          Runtime::getUndefinedValue(),
                          obj.getHermesValue())
                      .getStatus());

  // Make sure it is no longer configurable.
  ASSERT_TRUE(JSObject::getNamedDescriptorUnsafe(obj, runtime, *prop1ID, desc));
  ASSERT_FALSE(desc.flags.configurable);

  // Try to delete it.
  auto res = JSObject::deleteNamed(obj, runtime, *prop1ID);
  ASSERT_FALSE(*res);

  // Make sure isSealed works.
  EXPECT_CALLRESULT_BOOL(
      TRUE,
      lv.isSealedFn->executeCall1(
          lv.isSealedFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));
}

TEST_F(JSLibTest, ObjectFreezeTest) {
  struct : public Locals {
    PinnedValue<SymbolID> prop1ID;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> freezeFn;
    PinnedValue<Callable> isFrozenFn;
    PinnedValue<JSObject> obj;
    PinnedValue<> num;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  auto obj = createObject(runtime, lv.obj);

  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  ASSERT_RETURNED(
      (propRes = JSObject::getNamed_RJS(
           lv.objectCons, runtime, Predefined::getSymbolID(Predefined::freeze)))
          .getStatus());
  lv.freezeFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::isFrozen)))
                      .getStatus());
  lv.isFrozenFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // Create a property "obj.prop1".
  auto prop1ID =
      *getSymbolHandleForTest(runtime, createUTF16Ref(u"prop1"), lv.prop1ID);
  lv.num = HermesValue::encodeTrustedNumberValue(10);
  ASSERT_TRUE(
      JSObject::putNamed_RJS(obj, runtime, *prop1ID, lv.num) !=
      ExecutionStatus::EXCEPTION);

  // Make sure it is configurable.
  NamedPropertyDescriptor desc;
  ASSERT_TRUE(JSObject::getNamedDescriptorUnsafe(obj, runtime, *prop1ID, desc));
  ASSERT_TRUE(desc.flags.configurable);
  ASSERT_TRUE(desc.flags.writable);

  // Make sure it's not frozen.
  EXPECT_CALLRESULT_BOOL(
      FALSE,
      lv.isFrozenFn->executeCall1(
          lv.isFrozenFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));

  // obj.freeze().
  ASSERT_RETURNED(lv.freezeFn
                      ->executeCall1(
                          lv.freezeFn,
                          runtime,
                          Runtime::getUndefinedValue(),
                          obj.getHermesValue())
                      .getStatus());

  // Make sure it is no longer configurable or writable.
  ASSERT_TRUE(JSObject::getNamedDescriptorUnsafe(obj, runtime, *prop1ID, desc));
  ASSERT_FALSE(desc.flags.configurable);
  ASSERT_FALSE(desc.flags.writable);

  // Try to delete it.
  auto res = JSObject::deleteNamed(obj, runtime, *prop1ID);
  ASSERT_FALSE(*res);

  // Make sure isFrozen works.
  EXPECT_CALLRESULT_BOOL(
      TRUE,
      lv.isFrozenFn->executeCall1(
          lv.isFrozenFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));
}

TEST_F(JSLibTest, ObjectPreventExtensionsTest) {
  struct : public Locals {
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> preventExtensionsFn;
    PinnedValue<Callable> isExtensibleFn;
    PinnedValue<JSObject> obj;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  auto obj = createObject(runtime, lv.obj);

  GET_GLOBAL(Object);

  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::preventExtensions)))
                      .getStatus());
  lv.preventExtensionsFn.castAndSetHermesValue<Callable>(
      propRes->getHermesValue());

  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::isExtensible)))
                      .getStatus());
  lv.isExtensibleFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // Make sure it's extensible.
  EXPECT_CALLRESULT_BOOL(
      TRUE,
      lv.isExtensibleFn->executeCall1(
          lv.isExtensibleFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));

  // obj.preventExtensions().
  ASSERT_RETURNED(lv.preventExtensionsFn
                      ->executeCall1(
                          lv.preventExtensionsFn,
                          runtime,
                          Runtime::getUndefinedValue(),
                          obj.getHermesValue())
                      .getStatus());

  // Make sure isExtensible works.
  EXPECT_CALLRESULT_BOOL(
      FALSE,
      lv.isExtensibleFn->executeCall1(
          lv.isExtensibleFn,
          runtime,
          Runtime::getUndefinedValue(),
          obj.getHermesValue()));
}

TEST_F(JSLibTest, ObjectGetPrototypeOfTest) {
  struct : public Locals {
    PinnedValue<SymbolID> prop1ID;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> getPrototypeOfFn;
    PinnedValue<JSObject> objProto;
    PinnedValue<JSObject> obj2Proto;
    PinnedValue<JSObject> obj;
    PinnedValue<JSObject> obj2;
    PinnedValue<> num;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};
  auto obj = createObject(runtime, lv.obj);

  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::getPrototypeOf)))
                      .getStatus());
  lv.getPrototypeOfFn.castAndSetHermesValue<Callable>(
      propRes->getHermesValue());

  // Object.getPrototypeOf(obj).
  auto callRes = lv.getPrototypeOfFn->executeCall1(
      lv.getPrototypeOfFn,
      runtime,
      Runtime::getUndefinedValue(),
      obj.getHermesValue());
  ASSERT_RETURNED(callRes.getStatus());
  lv.objProto.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

  // Create a property "objProto.prop1".
  auto prop1ID =
      *getSymbolHandleForTest(runtime, createUTF16Ref(u"prop1"), lv.prop1ID);
  lv.num = HermesValue::encodeTrustedNumberValue(10);
  ASSERT_TRUE(
      JSObject::putNamed_RJS(lv.objProto, runtime, *prop1ID, lv.num) !=
      ExecutionStatus::EXCEPTION);

  auto obj2 = createObject(runtime, lv.obj2);

  // Object.getPrototypeOf(obj2).
  ASSERT_RETURNED((callRes = lv.getPrototypeOfFn->executeCall1(
                       lv.getPrototypeOfFn,
                       runtime,
                       Runtime::getUndefinedValue(),
                       obj2.getHermesValue()))
                      .getStatus());
  lv.obj2Proto.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

  // Make sure that the new object's prototype is correct.
  EXPECT_CALLRESULT_DOUBLE(
      10, JSObject::getNamed_RJS(lv.obj2Proto, runtime, *prop1ID));
}

TEST_F(JSLibTest, ObjectGetOwnPropertyDescriptorTest) {
  struct : public Locals {
    PinnedValue<SymbolID> prop1ID;
    PinnedValue<SymbolID> prop1ID2;
    PinnedValue<Domain> domain;
    PinnedValue<JSFunction> getter;
    PinnedValue<JSFunction> setter;
    PinnedValue<PropertyAccessor> accessor;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> getOwnPropertyDescriptorFn;
    PinnedValue<JSObject> desc;
    PinnedValue<JSObject> obj;
    PinnedValue<> num;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  {
    auto obj = createObject(runtime, lv.obj);

    GET_GLOBAL(Object);
    lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

    ASSERT_RETURNED(
        (propRes = JSObject::getNamed_RJS(
             lv.objectCons,
             runtime,
             Predefined::getSymbolID(Predefined::getOwnPropertyDescriptor)))
            .getStatus());
    lv.getOwnPropertyDescriptorFn.castAndSetHermesValue<Callable>(
        propRes->getHermesValue());

    // Create a property "objProto.prop1".
    auto prop1ID =
        *getSymbolHandleForTest(runtime, createUTF16Ref(u"prop1"), lv.prop1ID);
    lv.num = HermesValue::encodeTrustedNumberValue(10);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(obj, runtime, *prop1ID, lv.num) !=
        ExecutionStatus::EXCEPTION);

    // Object.getOwnPropertyDescriptor(obj).
    auto callRes = Callable::executeCall2(
        lv.getOwnPropertyDescriptorFn,
        runtime,
        Runtime::getUndefinedValue(),
        obj.getHermesValue(),
        HermesValue::encodeStringValue(
            runtime.getStringPrimFromSymbolID(*prop1ID)));
    ASSERT_RETURNED(callRes.getStatus());
    lv.desc.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

    EXPECT_CALLRESULT_BOOL(
        TRUE,
        JSObject::getNamed_RJS(
            lv.desc, runtime, Predefined::getSymbolID(Predefined::writable)));
    EXPECT_CALLRESULT_BOOL(
        TRUE,
        JSObject::getNamed_RJS(
            lv.desc, runtime, Predefined::getSymbolID(Predefined::enumerable)));
    EXPECT_CALLRESULT_BOOL(
        TRUE,
        JSObject::getNamed_RJS(
            lv.desc,
            runtime,
            Predefined::getSymbolID(Predefined::configurable)));
    EXPECT_CALLRESULT_DOUBLE(
        10,
        JSObject::getNamed_RJS(
            lv.desc, runtime, Predefined::getSymbolID(Predefined::value)));
  }

  {
    auto obj = createObject(runtime, lv.obj);

    GET_GLOBAL(Object);
    lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

    ASSERT_RETURNED(
        (propRes = JSObject::getNamed_RJS(
             lv.objectCons,
             runtime,
             Predefined::getSymbolID(Predefined::getOwnPropertyDescriptor)))
            .getStatus());
    lv.getOwnPropertyDescriptorFn.castAndSetHermesValue<Callable>(
        propRes->getHermesValue());

    // Create a property "objProto.prop1".
    auto prop1ID =
        *getSymbolHandleForTest(runtime, createUTF16Ref(u"prop1"), lv.prop1ID2);

    DefinePropertyFlags dpf{};
    dpf.setGetter = 1;
    dpf.setSetter = 1;
    dpf.setConfigurable = 1;
    dpf.configurable = 1;
    dpf.setEnumerable = 1;
    dpf.enumerable = 1;
    auto runtimeModule = RuntimeModule::createUninitialized(runtime, domain);

    SimpleBytecodeBuilder BMG;
    BytecodeInstructionGenerator BFG;
    BFG.emitLoadConstDouble(0, 18);
    BFG.emitRet(0);
    BMG.addFunction(1, 1, BFG.acquireBytecode());
    auto *codeBlock = createSimpleCodeBlock(runtimeModule, runtime, BMG);
    lv.domain = runtimeModule->getDomainUnsafe(runtime);
    lv.getter = JSFunction::create(
        runtime,
        lv.domain,
        runtime.makeNullHandle<JSObject>(),
        runtime.makeNullHandle<Environment>(),
        codeBlock);
    lv.setter = JSFunction::create(
        runtime,
        lv.domain,
        runtime.makeNullHandle<JSObject>(),
        runtime.makeNullHandle<Environment>(),
        codeBlock);
    lv.accessor = PropertyAccessor::create(runtime, lv.getter, lv.setter);
    ASSERT_TRUE(
        JSObject::defineOwnProperty(obj, runtime, *prop1ID, dpf, lv.accessor) !=
        ExecutionStatus::EXCEPTION);

    // Object.getOwnPropertyDescriptor(obj).
    auto callRes = Callable::executeCall2(
        lv.getOwnPropertyDescriptorFn,
        runtime,
        Runtime::getUndefinedValue(),
        obj.getHermesValue(),
        HermesValue::encodeStringValue(
            runtime.getStringPrimFromSymbolID(*prop1ID)));
    ASSERT_RETURNED(callRes.getStatus());
    lv.desc.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

    EXPECT_CALLRESULT_BOOL(
        TRUE,
        JSObject::getNamed_RJS(
            lv.desc, runtime, Predefined::getSymbolID(Predefined::enumerable)));
    EXPECT_CALLRESULT_BOOL(
        TRUE,
        JSObject::getNamed_RJS(
            lv.desc,
            runtime,
            Predefined::getSymbolID(Predefined::configurable)));
    ASSERT_RETURNED(
        (propRes = JSObject::getNamed_RJS(
             lv.desc, runtime, Predefined::getSymbolID(Predefined::get)))
            .getStatus());
    EXPECT_EQ(lv.getter.get(), (*propRes)->getPointer());
    ASSERT_RETURNED(
        (propRes = JSObject::getNamed_RJS(
             lv.desc, runtime, Predefined::getSymbolID(Predefined::set)))
            .getStatus());
    EXPECT_EQ(lv.setter.get(), (*propRes)->getPointer());
  }
}

TEST_F(JSLibTest, ObjectDefinePropertyTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> propHandle;
    PinnedValue<SymbolID> propID;
    PinnedValue<StringPrimitive> tmp;
    PinnedValue<SymbolID> propID2;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> definePropertyFn;
    PinnedValue<Callable> toStringFn;
    PinnedValue<JSObject> attributes;
    PinnedValue<JSObject> accessorAttributes;
    PinnedValue<> value;
    PinnedValue<> prop;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  // Get global object.
  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  // Get Object.defineProperty() function.
  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::defineProperty),
                       PropOpFlags().plusMustExist()))
                      .getStatus());
  lv.definePropertyFn.castAndSetHermesValue<Callable>(
      propRes->getHermesValue());

  {
    // Create a PropertyDescriptor object with enumerable and configurable set.
    auto attributes = createObject(runtime, lv.attributes);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            attributes,
            runtime,
            Predefined::getSymbolID(Predefined::enumerable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            attributes,
            runtime,
            Predefined::getSymbolID(Predefined::configurable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());

    // Add value to the PropertyDescriptor.
    lv.value = HermesValue::encodeTrustedNumberValue(123);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            attributes,
            runtime,
            Predefined::getSymbolID(Predefined::value),
            lv.value,
            PropOpFlags().plusThrowOnError())
            .getValue());

    // Call Object.defineProperty() with prop.
    auto propHandle =
        createNoThrowForTest(runtime, createUTF16Ref(u"newkey"), lv.propHandle);
    ASSERT_RETURNED(lv.definePropertyFn
                        ->executeCall3(
                            lv.definePropertyFn,
                            runtime,
                            Runtime::getUndefinedValue(),
                            lv.objectCons.getHermesValue(),
                            propHandle.getHermesValue(),
                            attributes.getHermesValue(),
                            false)
                        .getStatus());

    // Now fetch the property/value and verify it matches the setup.
    NamedPropertyDescriptor desc;
    auto propID =
        valueToSymbolIDForTest(runtime, propHandle, lv.propID).getValue();
    JSObject::getNamedDescriptorUnsafe(lv.objectCons, runtime, *propID, desc);
    EXPECT_TRUE(desc.flags.enumerable);
    EXPECT_TRUE(desc.flags.configurable);
    EXPECT_FALSE(desc.flags.writable);

    EXPECT_CALLRESULT_DOUBLE(
        123,
        JSObject::getNamed_RJS(
            lv.objectCons, runtime, *propID, PropOpFlags().plusMustExist()));
  }

  {
    // Test getter and setters in the attributes.
    // Use toString() as the setter and the getter.
    auto accessorAttributes = createObject(runtime, lv.accessorAttributes);
    auto propRes = JSObject::getNamed_RJS(
        accessorAttributes,
        runtime,
        Predefined::getSymbolID(Predefined::toString));
    ASSERT_RETURNED(propRes.getStatus());
    lv.toStringFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            accessorAttributes,
            runtime,
            Predefined::getSymbolID(Predefined::set),
            lv.toStringFn,
            PropOpFlags().plusThrowOnError())
            .getValue());

    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            accessorAttributes,
            runtime,
            Predefined::getSymbolID(Predefined::get),
            lv.toStringFn,
            PropOpFlags().plusThrowOnError())
            .getValue());

    // Call Object.defineProperty() with prop.
    lv.prop = HermesValue::encodeStringValue(
        createNoThrowForTest(runtime, createUTF16Ref(u"newkey1"), lv.tmp)
            .get());
    ASSERT_RETURNED(lv.definePropertyFn
                        ->executeCall3(
                            lv.definePropertyFn,
                            runtime,
                            Runtime::getUndefinedValue(),
                            lv.objectCons.getHermesValue(),
                            lv.prop.get(),
                            accessorAttributes.getHermesValue(),
                            false)
                        .getStatus());

    // Now fetch the property/value and verify it matches the setup.
    NamedPropertyDescriptor desc;
    auto propID =
        valueToSymbolIDForTest(runtime, lv.prop, lv.propID2).getValue();
    JSObject::getNamedDescriptorUnsafe(lv.objectCons, runtime, *propID, desc);
    EXPECT_TRUE(desc.flags.accessor);
    EXPECT_FALSE(desc.flags.writable);

    // Get the accessor and verify it has the correct setter and getter.
    PseudoHandle<> accessor = std::move(
        JSObject::getNamedSlotValue(lv.objectCons, runtime, desc).getValue());
    ASSERT_TRUE(accessor->isPointer());
    ASSERT_TRUE(accessor->getPointer() != nullptr);

    auto accessorPtr =
        PseudoHandle<PropertyAccessor>::dyn_vmcast(std::move(accessor));
    ASSERT_TRUE(accessorPtr.get() != nullptr);
    EXPECT_EQ(
        accessorPtr->getter.get(runtime),
        vmcast<Callable>(lv.toStringFn.getHermesValue()));
    EXPECT_EQ(
        accessorPtr->setter.get(runtime),
        vmcast<Callable>(lv.toStringFn.getHermesValue()));

    // Call the getter, it should return a string.
    ASSERT_RETURNED(
        (propRes = JSObject::getNamed_RJS(
             lv.objectCons, runtime, *propID, PropOpFlags().plusMustExist()))
            .getStatus());
    EXPECT_TRUE((*propRes)->isString());
  }
}

TEST_F(JSLibTest, ObjectDefinePropertiesTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str1;
    PinnedValue<SymbolID> id1;
    PinnedValue<StringPrimitive> str2;
    PinnedValue<SymbolID> id2;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> definePropertiesFn;
    PinnedValue<JSObject> properties;
    PinnedValue<JSObject> property1;
    PinnedValue<JSObject> property2;
    PinnedValue<JSObject> obj;
    PinnedValue<> value1;
    PinnedValue<> value2;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  createNoThrowForTest(runtime, createUTF16Ref(u"key1"), lv.str1);
  auto id1 = valueToSymbolIDForTest(runtime, lv.str1, lv.id1).getValue();

  createNoThrowForTest(runtime, createUTF16Ref(u"key2"), lv.str2);
  auto id2 = valueToSymbolIDForTest(runtime, lv.str2, lv.id2).getValue();

  auto properties = createObject(runtime, lv.properties);

  // Create the first property descriptor object.
  {
    auto property1 = createObject(runtime, lv.property1);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::enumerable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::configurable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    lv.value1 = HermesValue::encodeTrustedNumberValue(123);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::value),
            lv.value1,
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            properties,
            runtime,
            *id1,
            property1,
            PropOpFlags().plusThrowOnError())
            .getValue());
  }
  // Create the second property descriptor object.
  {
    auto property2 = createObject(runtime, lv.property2);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property2,
            runtime,
            Predefined::getSymbolID(Predefined::writable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    lv.value2 = HermesValue::encodeNullValue();
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property2,
            runtime,
            Predefined::getSymbolID(Predefined::value),
            lv.value2,
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            properties,
            runtime,
            *id2,
            property2,
            PropOpFlags().plusThrowOnError())
            .getValue());
  }
  // Get global object.
  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  // Get Object.defineProperties() function.
  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::defineProperties),
                       PropOpFlags().plusMustExist()))
                      .getStatus());
  lv.definePropertiesFn.castAndSetHermesValue<Callable>(
      propRes->getHermesValue());

  // Define the properties.
  auto obj = createObject(runtime, lv.obj);
  ASSERT_RETURNED(lv.definePropertiesFn
                      ->executeCall2(
                          lv.definePropertiesFn,
                          runtime,
                          Runtime::getUndefinedValue(),
                          obj.getHermesValue(),
                          properties.getHermesValue(),
                          false)
                      .getStatus());

  // Verify the first property.
  {
    NamedPropertyDescriptor desc;
    JSObject::getNamedDescriptorUnsafe(obj, runtime, *id1, desc);
    EXPECT_TRUE(desc.flags.enumerable);
    EXPECT_TRUE(desc.flags.configurable);
    EXPECT_FALSE(desc.flags.writable);
    EXPECT_EQ(
        JSObject::getNamedSlotValue(obj, runtime, desc).getValue()->getDouble(),
        123);
  }

  // Verify the second property.
  {
    NamedPropertyDescriptor desc;
    JSObject::getNamedDescriptorUnsafe(obj, runtime, *id2, desc);
    EXPECT_TRUE(desc.flags.writable);
    EXPECT_FALSE(desc.flags.enumerable);
    EXPECT_FALSE(desc.flags.configurable);
    EXPECT_TRUE(
        JSObject::getNamedSlotValue(obj, runtime, desc).getValue()->isNull());
  }
}

TEST_F(JSLibTest, ObjectCreateTest) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str1;
    PinnedValue<SymbolID> id1;
    PinnedValue<StringPrimitive> str2;
    PinnedValue<SymbolID> id2;
    PinnedValue<JSObject> objectCons;
    PinnedValue<Callable> createFn;
    PinnedValue<JSObject> obj;
    PinnedValue<JSObject> properties;
    PinnedValue<JSObject> property1;
    PinnedValue<JSObject> property2;
    PinnedValue<JSObject> prototype;
    PinnedValue<> value1;
    PinnedValue<> value2;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  createNoThrowForTest(runtime, createUTF16Ref(u"key1"), lv.str1);
  auto id1 = valueToSymbolIDForTest(runtime, lv.str1, lv.id1).getValue();

  createNoThrowForTest(runtime, createUTF16Ref(u"key2"), lv.str2);
  auto id2 = valueToSymbolIDForTest(runtime, lv.str2, lv.id2).getValue();

  auto properties = createObject(runtime, lv.properties);

  // Create the first property descriptor object.
  {
    auto property1 = createObject(runtime, lv.property1);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::enumerable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::configurable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    lv.value1 = HermesValue::encodeTrustedNumberValue(123);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property1,
            runtime,
            Predefined::getSymbolID(Predefined::value),
            lv.value1,
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            properties,
            runtime,
            *id1,
            property1,
            PropOpFlags().plusThrowOnError())
            .getValue());
  }
  // Create the second property descriptor object.
  {
    auto property2 = createObject(runtime, lv.property2);
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property2,
            runtime,
            Predefined::getSymbolID(Predefined::writable),
            Runtime::getBoolValue(true),
            PropOpFlags().plusThrowOnError())
            .getValue());
    lv.value2 = HermesValue::encodeNullValue();
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            property2,
            runtime,
            Predefined::getSymbolID(Predefined::value),
            lv.value2,
            PropOpFlags().plusThrowOnError())
            .getValue());
    ASSERT_TRUE(
        JSObject::putNamed_RJS(
            properties,
            runtime,
            *id2,
            property2,
            PropOpFlags().plusThrowOnError())
            .getValue());
  }
  // Get global object.
  GET_GLOBAL(Object);
  lv.objectCons.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  // Get Object.create() function.
  ASSERT_RETURNED((propRes = JSObject::getNamed_RJS(
                       lv.objectCons,
                       runtime,
                       Predefined::getSymbolID(Predefined::create),
                       PropOpFlags().plusMustExist()))
                      .getStatus());
  lv.createFn.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // Call Object.create().
  auto prototype = createObject(runtime, lv.prototype);
  auto callRes = lv.createFn->executeCall2(
      lv.createFn,
      runtime,
      Runtime::getUndefinedValue(),
      prototype.getHermesValue(),
      properties.getHermesValue(),
      false);
  ASSERT_RETURNED(callRes.getStatus());

  lv.obj.castAndSetHermesValue<JSObject>(callRes->getHermesValue());

  // Verify the first property.
  {
    NamedPropertyDescriptor desc;
    JSObject::getNamedDescriptorUnsafe(lv.obj, runtime, *id1, desc);
    EXPECT_TRUE(desc.flags.enumerable);
    EXPECT_TRUE(desc.flags.configurable);
    EXPECT_FALSE(desc.flags.writable);
    EXPECT_EQ(
        JSObject::getNamedSlotValue(lv.obj, runtime, desc)
            .getValue()
            ->getDouble(),
        123);
  }

  // Verify the second property.
  {
    NamedPropertyDescriptor desc;
    JSObject::getNamedDescriptorUnsafe(lv.obj, runtime, *id2, desc);
    EXPECT_TRUE(desc.flags.writable);
    EXPECT_FALSE(desc.flags.enumerable);
    EXPECT_FALSE(desc.flags.configurable);
    EXPECT_TRUE(
        JSObject::getNamedSlotValue(lv.obj, runtime, desc)
            .getValue()
            ->isNull());
  }
}

TEST_F(JSLibTest, CreateStringTest) {
  struct : public Locals {
    PinnedValue<Callable> stringCons;
    PinnedValue<JSObject> prototype;
    PinnedValue<JSObject> newStr;
  } lv;
  LocalsRAII lraii_lv(runtime, &lv);
  CallResult<PseudoHandle<>> propRes{ExecutionStatus::EXCEPTION};

  // String constructor.
  GET_GLOBAL(String);
  lv.stringCons.castAndSetHermesValue<Callable>(propRes->getHermesValue());

  // String.prototype.
  GET_VALUE(lv.stringCons, prototype);
  lv.prototype.castAndSetHermesValue<JSObject>(propRes->getHermesValue());

  // create a new instance.
  auto crtRes = Callable::executeCall0(
      lv.stringCons, runtime, Runtime::getUndefinedValue(), true);
  ASSERT_RETURNED(crtRes.getStatus());
  lv.newStr.castAndSetHermesValue<JSObject>(crtRes->getHermesValue());

  // Make sure the prototype is correct.
  ASSERT_EQ(lv.prototype.get(), lv.newStr->getParent(runtime));
}

TEST_F(JSLibTest, SmallSortTest) {
  auto cmpByLen = [](void *, Runtime &runtime) -> CallResult<HermesValue> {
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    int a = static_cast<int>(args.getArg(0).getString()->getStringLength());
    int b = static_cast<int>(args.getArg(1).getString()->getStringLength());
    return HermesValue::encodeTrustedNumberValue(a - b);
  };

  struct : Locals {
    PinnedValue<ArrayStorageSmall> storage;
    PinnedValue<Callable> compareFn;
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.compareFn = NativeFunction::create(
      runtime,
      nullptr,
      cmpByLen,
      Predefined::getSymbolID(Predefined::emptyString),
      2);

  // Small stability test with duplicates.
  std::vector<std::string> words = {
      "zero",
      "one",
      "two",
      "three",
      "four",
      "five",
      "six",
      "seven",
      "eight",
      "nine"};
  auto sRes = ArrayStorageSmall::create(runtime, words.size(), words.size());
  ASSERT_RETURNED(sRes.getStatus());
  lv.storage.castAndSetHermesValue<ArrayStorageSmall>(*sRes);
  for (uint32_t i = 0; i < words.size(); ++i) {
    auto strRes = StringPrimitive::create(
        runtime, ASCIIRef{words[i].data(), words[i].size()});
    ASSERT_RETURNED(strRes.getStatus());
    lv.str.castAndSetHermesValue<StringPrimitive>(*strRes);
    lv.storage->set(
        i,
        SmallHermesValue::encodeStringValue(lv.str.get(), runtime),
        runtime.getHeap());
  }
  ASSERT_RETURNED(timSort(runtime, lv.storage, words.size(), lv.compareFn));
  std::vector<std::string> expected = {
      "one",
      "two",
      "six",
      "zero",
      "four",
      "five",
      "nine",
      "three",
      "seven",
      "eight"};
  for (uint32_t i = 0; i < expected.size(); ++i) {
    EXPECT_STRINGPRIM(
        expected[i].c_str(), lv.storage->at(i).unboxToHV(runtime));
  }

  // Exhaustive test of all 7! permutations of 7 unique elements.
  auto pRes = ArrayStorageSmall::create(runtime, 7, 7);
  ASSERT_RETURNED(pRes.getStatus());
  lv.storage.castAndSetHermesValue<ArrayStorageSmall>(*pRes);
  std::vector<uint32_t> perm = {0, 1, 2, 3, 4, 5, 6};
  do {
    for (uint32_t i = 0; i < 7; ++i) {
      std::string s(perm[i], 'x');
      auto strRes =
          StringPrimitive::create(runtime, ASCIIRef{s.data(), s.size()});
      ASSERT_RETURNED(strRes.getStatus());
      lv.str.castAndSetHermesValue<StringPrimitive>(*strRes);
      lv.storage->set(
          i,
          SmallHermesValue::encodeStringValue(lv.str.get(), runtime),
          runtime.getHeap());
    }
    ASSERT_RETURNED(timSort(runtime, lv.storage, 7, lv.compareFn));
    for (uint32_t i = 0; i < 7; ++i) {
      EXPECT_EQ(i, lv.storage->at(i).getString(runtime)->getStringLength());
    }
  } while (std::next_permutation(perm.begin(), perm.end()));
}

TEST_F(JSLibTest, TimSortMinRunAndGallopTraceTest) {
  struct TraceCtx {
    std::vector<std::pair<int, int>> calls;
  };
  auto tracingCmp = [](void *ctx, Runtime &runtime) -> CallResult<HermesValue> {
    auto *tc = static_cast<TraceCtx *>(ctx);
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    int a = static_cast<int>(args.getArg(0).getNumber());
    int b = static_cast<int>(args.getArg(1).getNumber());
    tc->calls.emplace_back(a, b);
    return HermesValue::encodeTrustedNumberValue(a - b);
  };

  struct : Locals {
    PinnedValue<ArrayStorageSmall> storage;
    PinnedValue<Callable> compareFn;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto runTrace = [&](const std::vector<int> &input, TraceCtx &ctx) {
    ctx.calls.clear();
    lv.compareFn = NativeFunction::create(
        runtime,
        &ctx,
        tracingCmp,
        Predefined::getSymbolID(Predefined::emptyString),
        2);
    uint32_t n = static_cast<uint32_t>(input.size());
    auto sRes = ArrayStorageSmall::create(runtime, n, n);
    ASSERT_RETURNED(sRes.getStatus());
    lv.storage.castAndSetHermesValue<ArrayStorageSmall>(*sRes);
    for (uint32_t i = 0; i < n; ++i) {
      auto shv = SmallHermesValue::encodeNumberValue(input[i], runtime);
      lv.storage->set(i, shv, runtime.getHeap());
    }
    ASSERT_RETURNED(timSort(runtime, lv.storage, n, lv.compareFn));
    std::vector<int> sorted = input;
    std::sort(sorted.begin(), sorted.end());
    for (uint32_t i = 0; i < n; ++i) {
      EXPECT_EQ(
          sorted[i], static_cast<int>(lv.storage->at(i).getNumber(runtime)));
    }
  };

  auto makeDescPairs = [](uint32_t n) {
    std::vector<int> v(n);
    for (uint32_t i = 0; i + 1 < n; i += 2) {
      v[i] = static_cast<int>(i + 1);
      v[i + 1] = static_cast<int>(i);
    }
    if (n & 1)
      v[n - 1] = static_cast<int>(n - 1);
    return v;
  };

  // Trivial & minRun boundary lengths.
  for (uint32_t n : {0u, 1u, 2u, 31u, 32u, 33u, 64u, 65u}) {
    TraceCtx ctx;
    runTrace(makeDescPairs(n), ctx);
    if (n == 31) {
      // computeMinRun(31) == 31: single binarySort, zero merges, so value 16
      // is never compared against value 0 by a trim gallop.
      bool sawTrimProbe =
          std::any_of(ctx.calls.begin(), ctx.calls.end(), [](const auto &p) {
            return p.first == 16 && p.second == 0;
          });
      EXPECT_FALSE(sawTrimProbe);
    } else if (n == 32) {
      // computeMinRun(32) == 16: runs [0..15] and [16..31]; Trim 1 probes
      // (16, 0), (16, 1), (16, 3), (16, 7), (16, 15) then clamps 31 -> 16
      // and trims all 16 elements.
      bool saw16v0 = false;
      bool saw16v15 = false;
      for (const auto &p : ctx.calls) {
        if (p.first == 16 && p.second == 0)
          saw16v0 = true;
        if (p.first == 16 && p.second == 15)
          saw16v15 = true;
      }
      EXPECT_TRUE(saw16v0);
      EXPECT_TRUE(saw16v15);
    } else if (n == 33) {
      // computeMinRun(33) == 17: splits pair (17, 16), so [0..17) holds
      // 0..15, 17 and [17..33) holds 16, 18..32. Trim 1 probes (16, 0) and
      // then binary-searches (16, 17) (strictly (16, 17), after (16, 0)).
      size_t idx16v0 = ctx.calls.size();
      bool saw16v17After = false;
      for (size_t i = 0; i < ctx.calls.size(); ++i) {
        const auto &p = ctx.calls[i];
        if (idx16v0 == ctx.calls.size() && p.first == 16 && p.second == 0) {
          idx16v0 = i;
        } else if (i > idx16v0 && p.first == 16 && p.second == 17) {
          saw16v17After = true;
          break;
        }
      }
      EXPECT_LT(idx16v0, ctx.calls.size());
      EXPECT_TRUE(saw16v17After);
    }
  }

  // Trailing singleton run (65 = 32 + 32 + 1).
  {
    std::vector<int> v;
    for (int i = 100; i < 132; ++i)
      v.push_back(i);
    for (int i = 50; i < 82; ++i)
      v.push_back(i);
    v.push_back(0);
    TraceCtx ctx;
    runTrace(v, ctx);
  }

  // Gallop maxOfs clamp witness (non-power-of-two len1 = 20, N = 40, minRun =
  // 20).
  {
    std::vector<int> v;
    for (int i = 0; i < 20; ++i)
      v.push_back(i);
    v.push_back(18);
    for (int i = 20; i < 39; ++i)
      v.push_back(i);
    ASSERT_EQ(40u, v.size());
    TraceCtx ctx;
    runTrace(v, ctx);
    // Discovery takes 39 calls (0..38); Trim 1 starts at call 39 and must probe
    // (18, 0), (18, 1), (18, 3), (18, 7), (18, 15), clamp 31 -> 20, then
    // binary-search (18, 18) and (18, 19).
    ASSERT_GE(ctx.calls.size(), 46u);
    EXPECT_EQ(std::make_pair(18, 0), ctx.calls[39]);
    EXPECT_EQ(std::make_pair(18, 1), ctx.calls[40]);
    EXPECT_EQ(std::make_pair(18, 3), ctx.calls[41]);
    EXPECT_EQ(std::make_pair(18, 7), ctx.calls[42]);
    EXPECT_EQ(std::make_pair(18, 15), ctx.calls[43]);
    EXPECT_EQ(std::make_pair(18, 18), ctx.calls[44]);
    EXPECT_EQ(std::make_pair(18, 19), ctx.calls[45]);
  }
}

using LargeHeapJSLibTest = LargeHeapRuntimeTestFixture;

TEST_F(LargeHeapJSLibTest, TimSortStabilityAndInconsistentTest) {
  // 50,000 shuffled elements with 10x key duplication; low 20 bits hold
  // original index, high bits hold key (exact in IEEE-754 double).
  auto cmpByKey = [](void *, Runtime &runtime) -> CallResult<HermesValue> {
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    uint64_t a = static_cast<uint64_t>(args.getArg(0).getNumber()) >> 20;
    uint64_t b = static_cast<uint64_t>(args.getArg(1).getNumber()) >> 20;
    return HermesValue::encodeTrustedNumberValue(a < b ? -1 : (a > b ? 1 : 0));
  };

  struct : Locals {
    PinnedValue<ArrayStorageSmall> storage;
    PinnedValue<Callable> compareFn;
  } lv;
  LocalsRAII lraii{runtime, &lv};
  lv.compareFn = NativeFunction::create(
      runtime,
      nullptr,
      cmpByKey,
      Predefined::getSymbolID(Predefined::emptyString),
      2);

  constexpr uint32_t kSize = 50000;
  std::vector<uint64_t> v(kSize);
  for (uint32_t i = 0; i < kSize; ++i)
    v[i] = (static_cast<uint64_t>(i / 10) << 20);
  std::shuffle(v.begin(), v.end(), std::mt19937_64(42));
  for (uint32_t i = 0; i < kSize; ++i)
    v[i] |= i;

  auto sRes = ArrayStorageSmall::create(runtime, kSize, kSize);
  ASSERT_RETURNED(sRes.getStatus());
  lv.storage.castAndSetHermesValue<ArrayStorageSmall>(*sRes);
  for (uint32_t i = 0; i < kSize; ++i) {
    auto shv =
        SmallHermesValue::encodeNumberValue(static_cast<double>(v[i]), runtime);
    lv.storage->set(i, shv, runtime.getHeap());
  }
  ASSERT_RETURNED(timSort(runtime, lv.storage, kSize, lv.compareFn));
  for (uint32_t i = 0; i < kSize; ++i) {
    uint64_t cur = static_cast<uint64_t>(lv.storage->at(i).getNumber(runtime));
    EXPECT_EQ(i / 10, cur >> 20);
    if (i > 0) {
      uint64_t prev =
          static_cast<uint64_t>(lv.storage->at(i - 1).getNumber(runtime));
      if ((prev >> 20) == (cur >> 20))
        EXPECT_LT(prev & 0xfffff, cur & 0xfffff);
    }
  }

  // Edge-case and inconsistent comparators: constant -1/0/+1 (single-run /
  // full-reverse edge cases), RandomLess, and deterministic mid-merge sign
  // flips for both mergeLo and mergeHi. Verify completion and exact
  // permutation of {0..N-1}.
  auto verifyPermutation = [&](uint32_t n) {
    std::vector<bool> seen(n, false);
    for (uint32_t i = 0; i < n; ++i) {
      int val = static_cast<int>(lv.storage->at(i).getNumber(runtime));
      ASSERT_GE(val, 0);
      ASSERT_LT(static_cast<uint32_t>(val), n);
      EXPECT_FALSE(seen[val]) << "duplicate element " << val;
      seen[val] = true;
    }
  };

  auto fillSequential = [&](const std::vector<int> &vals) {
    uint32_t n = static_cast<uint32_t>(vals.size());
    auto res = ArrayStorageSmall::create(runtime, n, n);
    ASSERT_RETURNED(res.getStatus());
    lv.storage.castAndSetHermesValue<ArrayStorageSmall>(*res);
    for (uint32_t i = 0; i < n; ++i) {
      auto shv = SmallHermesValue::encodeNumberValue(vals[i], runtime);
      lv.storage->set(i, shv, runtime.getHeap());
    }
  };

  // Constant comparators (-1, 0, +1).
  auto constCmp = [](void *ctx, Runtime &runtime) -> CallResult<HermesValue> {
    int c = *static_cast<int *>(ctx);
    return HermesValue::encodeTrustedNumberValue(c);
  };
  for (int c : {-1, 0, 1}) {
    std::vector<int> vals(200);
    std::iota(vals.begin(), vals.end(), 0);
    fillSequential(vals);
    lv.compareFn = NativeFunction::create(
        runtime,
        &c,
        constCmp,
        Predefined::getSymbolID(Predefined::emptyString),
        2);
    ASSERT_RETURNED(timSort(runtime, lv.storage, 200, lv.compareFn));
    verifyPermutation(200);
  }

  // RandomLess on 10,000 uniquely tagged elements.
  std::mt19937_64 rng(12345);
  auto randomCmp = [](void *ctx, Runtime &runtime) -> CallResult<HermesValue> {
    auto *r = static_cast<std::mt19937_64 *>(ctx);
    return HermesValue::encodeTrustedNumberValue(
        static_cast<int>((*r)() % 3) - 1);
  };
  {
    std::vector<int> vals(10000);
    std::iota(vals.begin(), vals.end(), 0);
    fillSequential(vals);
    lv.compareFn = NativeFunction::create(
        runtime,
        &rng,
        randomCmp,
        Predefined::getSymbolID(Predefined::emptyString),
        2);
    ASSERT_RETURNED(timSort(runtime, lv.storage, 10000, lv.compareFn));
    verifyPermutation(10000);
  }

  // Deterministic mid-merge flip comparator (mergeLo at call 65; mergeHi at
  // call 81).
  struct FlipCtx {
    uint32_t calls;
    uint32_t flipAt;
  };
  auto flipCmp = [](void *ctx, Runtime &runtime) -> CallResult<HermesValue> {
    auto *fc = static_cast<FlipCtx *>(ctx);
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    int a = static_cast<int>(args.getArg(0).getNumber());
    int b = static_cast<int>(args.getArg(1).getNumber());
    int diff = a - b;
    if (fc->calls++ >= fc->flipAt)
      diff = -diff;
    return HermesValue::encodeTrustedNumberValue(diff);
  };
  {
    // mergeLo: [32..63], [0..31], discovery = 0..62, trims = 63..64, flip = 65.
    std::vector<int> vals;
    for (int i = 32; i < 64; ++i)
      vals.push_back(i);
    for (int i = 0; i < 32; ++i)
      vals.push_back(i);
    fillSequential(vals);
    FlipCtx fc{0, 65};
    lv.compareFn = NativeFunction::create(
        runtime,
        &fc,
        flipCmp,
        Predefined::getSymbolID(Predefined::emptyString),
        2);
    ASSERT_RETURNED(timSort(runtime, lv.storage, 64, lv.compareFn));
    EXPECT_GT(fc.calls, 65u);
    verifyPermutation(64);
  }
  {
    // mergeHi: [20..79] (60), [0..19] (20), discovery = 0..78, trims = 79..80,
    // flip = 81.
    std::vector<int> vals;
    for (int i = 20; i < 80; ++i)
      vals.push_back(i);
    for (int i = 0; i < 20; ++i)
      vals.push_back(i);
    fillSequential(vals);
    FlipCtx fc{0, 81};
    lv.compareFn = NativeFunction::create(
        runtime,
        &fc,
        flipCmp,
        Predefined::getSymbolID(Predefined::emptyString),
        2);
    ASSERT_RETURNED(timSort(runtime, lv.storage, 80, lv.compareFn));
    EXPECT_GT(fc.calls, 81u);
    verifyPermutation(80);
  }
}

TEST_F(LargeHeapJSLibTest, TimSortMovingGCMidMergeTest) {
  // Two 32-element ascending runs of freshly allocated StringPrimitives:
  // discovery = calls 0..62, Trim 1 = call 63, Trim 2 = call 64, mergeLo body
  // starts at call 65 while lv_.tmp holds 32 live StringPrimitives.
  struct GCCtx {
    uint32_t calls{0};
    unsigned gcsBefore{0};
    unsigned gcsAfter{0};
  } ctx;

  auto gcInMergeCmp = [](void *rawCtx,
                         Runtime &runtime) -> CallResult<HermesValue> {
    auto *c = static_cast<GCCtx *>(rawCtx);
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    uint32_t callNum = c->calls++;
    if (callNum == 66) {
      c->gcsBefore = runtime.getHeap().getNumGCs();
      runtime.collect("mid-merge-test");
      c->gcsAfter = runtime.getHeap().getNumGCs();
    }
    StringPrimitive *a = args.getArg(0).getString();
    StringPrimitive *b = args.getArg(1).getString();
    return HermesValue::encodeTrustedNumberValue(a->compare(b));
  };

  struct : Locals {
    PinnedValue<ArrayStorageSmall> arr;
    PinnedValue<StringPrimitive> str;
    PinnedValue<Callable> compareFn;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  constexpr uint32_t kN = 64;
  auto arrRes = ArrayStorageSmall::create(runtime, kN, kN);
  ASSERT_RETURNED(arrRes.getStatus());
  lv.arr.castAndSetHermesValue<ArrayStorageSmall>(*arrRes);

  auto makeTag = [](uint32_t k) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "str_%03u", k);
    return std::string(buf);
  };
  for (uint32_t i = 0; i < kN; ++i) {
    uint32_t key = (i < 32) ? (32 + i) : (i - 32);
    std::string s = makeTag(key);
    auto strRes =
        StringPrimitive::create(runtime, ASCIIRef{s.data(), s.size()});
    ASSERT_RETURNED(strRes.getStatus());
    lv.str.castAndSetHermesValue<StringPrimitive>(*strRes);
    lv.arr->set(
        i,
        SmallHermesValue::encodeStringValue(lv.str.get(), runtime),
        runtime.getHeap());
  }
  lv.str = nullptr;

  lv.compareFn = NativeFunction::create(
      runtime,
      &ctx,
      gcInMergeCmp,
      Predefined::getSymbolID(Predefined::emptyString),
      2);
  ASSERT_RETURNED(timSort(runtime, lv.arr, kN, lv.compareFn));
  EXPECT_GT(ctx.gcsAfter, ctx.gcsBefore);
  for (uint32_t i = 0; i < kN; ++i) {
    std::string expected = makeTag(i);
    EXPECT_STRINGPRIM(expected.c_str(), lv.arr->at(i).unboxToHV(runtime));
  }
}

#if HERMESVM_GCKIND == _HERMESVM_GCVALUE_HADES && HERMESVM_SANITIZE_HANDLES == 0
TEST_F(LargeHeapJSLibTest, TimSortHadesLargeObjectWriteBarrierTest) {
  auto &gc = runtime.getHeap();
  const uint32_t count = ArrayStorageSmall::capacityForAllocationSize(
                             GC::maxNormalAllocationSize()) +
      128;

  struct : Locals {
    PinnedValue<ArrayStorageSmall> arr;
    PinnedValue<StringPrimitive> youngStr;
    PinnedValue<Callable> compareFn;
  } lv;
  LocalsRAII lraii{runtime, &lv};

  auto arrRes = ArrayStorageSmall::create(runtime, count, count);
  ASSERT_RETURNED(arrRes.getStatus());
  lv.arr.castAndSetHermesValue<ArrayStorageSmall>(*arrRes);
  ASSERT_FALSE(gc.inYoungGen(lv.arr.get()));

  // Fill the two runs with inline-encodable numbers. A distinct number per
  // slot can exhaust the fixture's heap with boxed doubles in HV32.
  const uint32_t run2Start = count - 32;
  for (uint32_t i = 0; i < count; ++i) {
    auto shv =
        SmallHermesValue::encodeNumberValue(i < run2Start ? 1.0 : 2.0, runtime);
    lv.arr->set(i, shv, gc);
  }
  // Clean all cards and promote everything out of young gen.
  runtime.collect("clean");

  // Allocate a fresh young-gen string ordered before all numbers by
  // cmpStrBeforeNum below.
  const char *kYoungText = "0000000_young_barrier_test";
  auto strRes = StringPrimitive::create(
      runtime, ASCIIRef{kYoungText, std::strlen(kYoungText)});
  ASSERT_RETURNED(strRes.getStatus());
  lv.youngStr.castAndSetHermesValue<StringPrimitive>(*strRes);
  ASSERT_TRUE(gc.inYoungGen(lv.youngStr.get()));

  // Place youngStr at the start of Run 2 (tail card of arr; card 0 stays
  // clean).
  lv.arr->set(
      run2Start,
      SmallHermesValue::encodeStringValue(lv.youngStr.get(), runtime),
      gc);
  // Release our local root so only lv.arr references the young string.
  lv.youngStr = nullptr;

  // Custom comparator ordering any string before any number (zero allocations
  // during compare; only mergeHi's tiny 32-element tmp allocates).
  auto cmpStrBeforeNum = [](void *,
                            Runtime &runtime) -> CallResult<HermesValue> {
    NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
    HermesValue a = args.getArg(0);
    HermesValue b = args.getArg(1);
    if (a.isString() && b.isString())
      return HermesValue::encodeTrustedNumberValue(0);
    if (a.isString())
      return HermesValue::encodeTrustedNumberValue(-1);
    if (b.isString())
      return HermesValue::encodeTrustedNumberValue(1);
    double da = a.getNumber();
    double db = b.getNumber();
    return HermesValue::encodeTrustedNumberValue(
        da < db ? -1 : (da > db ? 1 : 0));
  };
  lv.compareFn = NativeFunction::create(
      runtime,
      nullptr,
      cmpStrBeforeNum,
      Predefined::getSymbolID(Predefined::emptyString),
      2);

  // Trim 2 trims the 31 trailing numbers of Run 2, leaving len2 == 1; mergeHi
  // moves youngStr into arr[0] via copyFromTmp through the large-object barrier
  // path (arr is in large-object space, card 0 was previously clean).
  ASSERT_RETURNED(timSort(runtime, lv.arr, count, lv.compareFn));
  ASSERT_TRUE(lv.arr->at(0).isString());
  ASSERT_TRUE(gc.inYoungGen(lv.arr->at(0).getString(runtime)));

  // Minor GC relies solely on remembered-set cards to evacuate and forward
  // arr[0]. Assert it was evacuated out of young gen BEFORE EXPECT_STRINGPRIM
  // allocates a new string in young gen.
  gc.collectWithOptions(
      "test", GCBase::GCOptions{.type = GCBase::GCType::Minor});
  ASSERT_TRUE(lv.arr->at(0).isString());
  ASSERT_FALSE(gc.inYoungGen(lv.arr->at(0).getString(runtime)));
  EXPECT_STRINGPRIM(kYoungText, lv.arr->at(0).unboxToHV(runtime));
}
#endif

class JSLibMockedEnvironmentTest : public RuntimeTestFixtureBase {
 public:
  JSLibMockedEnvironmentTest()
      : RuntimeTestFixtureBase(
            RuntimeConfig::Builder()
                .withGCConfig(kTestGCConfig)
                .withSynthTraceMode(::hermes::vm::SynthTraceMode::Tracing)
                .withEnableSampledStats(true)
                .build()) {}
};

} // anonymous namespace
