/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// ES2025 27.4 AsyncGeneratorFunction Objects.
//===----------------------------------------------------------------------===//
#include "JSLibInternal.h"

namespace hermes {
namespace vm {

/// 27.4.1.1 AsyncGeneratorFunction ( ...parameterArgs, bodyArg )
CallResult<HermesValue> asyncGeneratorFunctionConstructor(
    void *,
    Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  return createDynamicFunction(
      runtime, args, DynamicFunctionKind::AsyncGenerator);
}

HermesValue createAsyncGeneratorFunctionConstructor(Runtime &runtime) {
  struct : public Locals {
    PinnedValue<NativeConstructor> cons;
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto proto =
      Handle<JSObject>::vmcast(&runtime.asyncGeneratorFunctionPrototype);

  // 27.4.2 Properties of the AsyncGeneratorFunction Constructor
  // It has a [[Prototype]] internal slot whose value is %Function%.
  lv.cons.castAndSetHermesValue<NativeConstructor>(
      NativeConstructor::create(
          runtime,
          Handle<JSObject>::vmcast(&runtime.functionConstructor),
          nullptr,
          asyncGeneratorFunctionConstructor,
          1)
          .getHermesValue());

  auto st = Callable::defineNameLengthAndPrototype(
      lv.cons,
      runtime,
      Predefined::getSymbolID(Predefined::AsyncGeneratorFunction),
      1,
      proto,
      Callable::WritablePrototype::No);
  (void)st;
  assert(
      st != ExecutionStatus::EXCEPTION &&
      "defineNameLengthAndPrototype() failed");

  auto dpf = DefinePropertyFlags::getDefaultNewPropertyFlags();
  dpf.writable = 0;
  dpf.enumerable = 0;

  // 27.4.3.1 AsyncGeneratorFunction.prototype.constructor
  // The initial value is %AsyncGeneratorFunction%.
  defineProperty(
      runtime,
      proto,
      Predefined::getSymbolID(Predefined::constructor),
      lv.cons,
      dpf);

  // 27.4.3.2 AsyncGeneratorFunction.prototype.prototype
  // The initial value is %AsyncGeneratorPrototype%.
  defineProperty(
      runtime,
      proto,
      Predefined::getSymbolID(Predefined::prototype),
      runtime.asyncGeneratorPrototype,
      dpf);

  // 27.4.3.3 AsyncGeneratorFunction.prototype [ %Symbol.toStringTag% ]
  lv.str = runtime.getPredefinedString(Predefined::AsyncGeneratorFunction);
  defineProperty(
      runtime,
      proto,
      Predefined::getSymbolID(Predefined::SymbolToStringTag),
      lv.str,
      dpf);

  return lv.cons.getHermesValue();
}

} // namespace vm
} // namespace hermes
