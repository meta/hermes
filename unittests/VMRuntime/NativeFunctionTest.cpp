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
#include "hermes/VM/static_h.h"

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

/// What shermes generates for this function:
///   function (callback) { try { return callback(); } catch { return 1; } }
static SHLegacyValue callInTry(SHRuntime *shr) {
  struct {
    SHLocals head;
  } locals;
  SHLegacyValue *frame = _sh_enter(shr, &locals.head, 9);
  locals.head.count = 0;

  // Nothing allocates after this is set, so the GC need not know it.
  SHLegacyValue result;
  SHJmpBuf jmpBuf;
  if (_sh_try(shr, &jmpBuf) == 0) {
    frame[2] = _sh_ljs_param(frame, 1);
    frame[3] = _sh_ljs_undefined();
    frame[1] = _sh_ljs_undefined();
    result = _sh_ljs_call(shr, frame, 0);
  } else {
    _sh_catch_no_pop(shr, &locals.head, frame, 9);
    (void)_sh_get_clear_thrown_value(shr);
    result = _sh_ljs_double(1);
  }
  _sh_end_try(shr, &jmpBuf);
  _sh_leave(shr, &locals.head, frame);
  return result;
}

/// \return a new function that runs callInTry().
static PseudoHandle<NativeJSFunction> createCallInTry(Runtime &runtime) {
  // The stack trace of an error contains the name of the function.
  static SHSymbolID name =
      Predefined::getSymbolID(Predefined::emptyString).unsafeGetRaw();
  static SHUnit unit = [] {
    SHUnit res{};
    res.symbols = &name;
    return res;
  }();
  static const SHNativeFuncInfo info = [] {
    SHNativeFuncInfo res{};
    res.arg_count = 1;
    return res;
  }();
  return NativeJSFunction::create(
      runtime,
      Handle<JSObject>::vmcast(&runtime.functionPrototype),
      Runtime::makeNullHandle<Environment>(),
      callInTry,
      &info,
      &unit);
}

static CallResult<HermesValue> throwTypeError(void *, Runtime &runtime) {
  return runtime.raiseTypeError("test");
}

static CallResult<HermesValue> throwTimeoutError(void *, Runtime &runtime) {
  return runtime.raiseTimeoutError();
}

// A `try` in natively compiled JavaScript catches an ordinary error, but not
// one that JavaScript must not be able to catch.
TEST_F(NativeFunctionTest, UncatchableErrorInNativeTry) {
  struct : public Locals {
    PinnedValue<NativeJSFunction> fn;
    PinnedValue<NativeFunction> callback;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  lv.fn = createCallInTry(runtime);

  const SHJmpBuf *const jmpBuf = runtime.shCurJmpBuf;
  const SHLocals *const locals = runtime.shLocals;
  const StackFramePtr frame = runtime.getCurrentFrame();
  const PinnedHermesValue *const stackPointer = runtime.getStackPointer();
  auto callWith = [&](NativeFunctionPtr callback) {
    lv.callback = NativeFunction::create(
        runtime,
        nullptr,
        callback,
        Predefined::getSymbolID(Predefined::emptyString),
        0);
    auto res = Callable::executeCall1(
        lv.fn,
        runtime,
        Runtime::getUndefinedValue(),
        lv.callback.getHermesValue());
    EXPECT_EQ(jmpBuf, runtime.shCurJmpBuf);
    EXPECT_EQ(locals, runtime.shLocals);
    EXPECT_EQ(frame, runtime.getCurrentFrame());
    EXPECT_EQ(stackPointer, runtime.getStackPointer());
    return res;
  };

  {
    auto res = callWith(throwTypeError);
    ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    EXPECT_EQ(1, (*res)->getNumber());
  }
  ASSERT_EQ(
      ExecutionStatus::EXCEPTION, callWith(throwTimeoutError).getStatus());
  EXPECT_TRUE(isUncatchableError(runtime.getThrownValue()));
  runtime.clearThrownValue();
}
} // namespace
