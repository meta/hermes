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
#include "hermes/VM/JSGeneratorObject.h"
#include "hermes/VM/JSNativeFunctions.h"
#include "hermes/VM/JSTypedArray.h"
#include "hermes/VM/StaticHUtils.h"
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

/// \return a new function with one parameter that runs \p function.
static PseudoHandle<NativeJSFunction> createNativeFunction(
    Runtime &runtime,
    NativeJSFunctionPtr function) {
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
      function,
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

  lv.fn = createNativeFunction(runtime, callInTry);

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

/// The inner function of a generator in natively compiled JavaScript, reduced
/// to an error in the body.
static SHLegacyValue throwTimeoutErrorNatively(SHRuntime *shr) {
  (void)getRuntime(shr).raiseTimeoutError();
  _sh_throw_current(shr);
}

// A generator is completed after an uncatchable error has left it, like after
// any other exception, but none of its `finally` blocks runs.
TEST_F(NativeFunctionTest, UncatchableErrorInGenerator) {
  struct : public Locals {
    PinnedValue<NativeFunction> callback;
    PinnedValue<Callable> create;
    PinnedValue<Callable> resume;
    PinnedValue<NativeJSFunction> innerFunction;
    PinnedValue<> generator;
    PinnedValue<StringPrimitive> method;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto run = [&](const char *code) {
    auto res = runtime.run(code, "file.js", hermes::hbc::CompileFlags{});
    EXPECT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    return *res;
  };
  lv.create.castAndSetHermesValue<Callable>(
      run("(function (callback) {"
          "  function* g() {"
          "    try { callback(); yield 1; } finally { yield 2; }"
          "  }"
          "  return g();"
          "})"));
  lv.resume.castAndSetHermesValue<Callable>(
      run("(function (generator, method) {"
          "  var res = generator[method](7);"
          "  return res.done ? res.value : 'not done';"
          "})"));

  /// Call the method \p name of the generator with the argument 7.
  auto resume = [&](const char *name) -> CallResult<PseudoHandle<>> {
    lv.method = StringPrimitive::createNoThrow(runtime, name);
    return Callable::executeCall2(
        lv.resume,
        runtime,
        Runtime::getUndefinedValue(),
        lv.generator.getHermesValue(),
        lv.method.getHermesValue());
  };
  auto test = [&] {
    ASSERT_EQ(ExecutionStatus::EXCEPTION, resume("next").getStatus());
    EXPECT_TRUE(isUncatchableError(runtime.getThrownValue()));
    runtime.clearThrownValue();
    // Every method works, as often as needed.
    for (int i = 0; i < 2; ++i) {
      auto res = resume("next");
      ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
      EXPECT_TRUE((*res)->isUndefined());
      res = resume("return");
      ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
      ASSERT_TRUE((*res)->isNumber());
      EXPECT_EQ(7, (*res)->getNumber());
      ASSERT_EQ(ExecutionStatus::EXCEPTION, resume("throw").getStatus());
      ASSERT_TRUE(runtime.getThrownValue().isNumber());
      EXPECT_EQ(7, runtime.getThrownValue().getNumber());
      runtime.clearThrownValue();
    }
  };

  {
    SCOPED_TRACE("bytecode");
    lv.callback = NativeFunction::create(
        runtime,
        nullptr,
        throwTimeoutError,
        Predefined::getSymbolID(Predefined::emptyString),
        0);
    auto res = Callable::executeCall1(
        lv.create,
        runtime,
        Runtime::getUndefinedValue(),
        lv.callback.getHermesValue());
    ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    lv.generator = std::move(*res);
    test();
  }
  {
    SCOPED_TRACE("native");
    lv.innerFunction = createNativeFunction(runtime, throwTimeoutErrorNatively);
    auto res = JSGeneratorObject::create(
        runtime,
        lv.innerFunction,
        Handle<JSObject>::vmcast(&runtime.generatorPrototype));
    ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
    lv.generator = res->getHermesValue();
    test();
  }
}

// An async function is a generator too. If an uncatchable error leaves it after
// an `await`, it never goes on, and its promise stays pending.
TEST(AsyncFunctionTest, UncatchableError) {
  auto runtimePtr = Runtime::create(
      RuntimeConfig::Builder(kTestRTConfigBuilder)
          .withMicrotaskQueue(true)
          .build());
  Runtime &runtime = *runtimePtr;
  struct : public Locals {
    PinnedValue<NativeFunction> callback;
    PinnedValue<Callable> fn;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto res = runtime.run(
      "var log = '';"
      "(function (callback) {"
      "  async function f() {"
      "    try {"
      "      await null;"
      "      log += 'f ';"
      "      callback();"
      "    } finally {"
      "      log += 'finally ';"
      "    }"
      "  }"
      "  f().then("
      "      function () { log += 'resolved '; },"
      "      function () { log += 'rejected '; });"
      "  Promise.resolve().then(function () { log += 'job '; });"
      "})",
      "file.js",
      hermes::hbc::CompileFlags{});
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  lv.fn.castAndSetHermesValue<Callable>(*res);
  lv.callback = NativeFunction::create(
      runtime,
      nullptr,
      throwTimeoutError,
      Predefined::getSymbolID(Predefined::emptyString),
      0);
  ASSERT_EQ(
      ExecutionStatus::RETURNED,
      Callable::executeCall1(
          lv.fn,
          runtime,
          Runtime::getUndefinedValue(),
          lv.callback.getHermesValue())
          .getStatus());

  ASSERT_EQ(ExecutionStatus::EXCEPTION, runtime.drainJobs());
  EXPECT_TRUE(isUncatchableError(runtime.getThrownValue()));
  runtime.clearThrownValue();
  // The other jobs still run.
  ASSERT_EQ(ExecutionStatus::RETURNED, runtime.drainJobs());
  res = runtime.run("log === 'f job '", "file.js", hermes::hbc::CompileFlags{});
  ASSERT_EQ(ExecutionStatus::RETURNED, res.getStatus());
  EXPECT_TRUE(res->getBool());
}

} // namespace
