/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// ES6.0 25.1.2 The %IteratorPrototype% Object
//===----------------------------------------------------------------------===//
#include "JSLibInternal.h"

#include "hermes/VM/Runtime.h"

namespace hermes {
namespace vm {

void populateIteratorPrototype(Runtime &runtime) {
  struct : public Locals {
    PinnedValue<NativeFunction> iteratorFunc;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto proto = Handle<JSObject>::vmcast(&runtime.iteratorPrototype);

  lv.iteratorFunc = NativeFunction::create(
      runtime,
      nullptr,
      iteratorPrototypeIterator,
      Predefined::getSymbolID(Predefined::squareSymbolIterator),
      0);

  defineProperty(
      runtime,
      proto,
      Predefined::getSymbolID(Predefined::SymbolIterator),
      lv.iteratorFunc);

  defineMethod(
      runtime,
      proto,
      Predefined::getSymbolID(Predefined::SymbolDispose),
      Predefined::getSymbolID(Predefined::squareSymbolDispose),
      nullptr,
      iteratorPrototypeDispose,
      0,
      DefinePropertyFlags::getNewNonEnumerableFlags());
}

void populateAsyncIteratorPrototype(Runtime &runtime) {
  struct : public Locals {
    PinnedValue<NativeFunction> iteratorFunc;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // Like %IteratorPrototype%[Symbol.iterator], this returns `this`.
  lv.iteratorFunc = NativeFunction::create(
      runtime,
      nullptr,
      iteratorPrototypeIterator,
      Predefined::getSymbolID(Predefined::squareSymbolAsyncIterator),
      0);

  defineProperty(
      runtime,
      Handle<JSObject>::vmcast(&runtime.asyncIteratorPrototype),
      Predefined::getSymbolID(Predefined::SymbolAsyncIterator),
      lv.iteratorFunc);
}

CallResult<HermesValue> iteratorPrototypeIterator(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  return args.getThisArg();
}

/// ES2027 Iterator.prototype [ %Symbol.dispose% ] ( )
CallResult<HermesValue> iteratorPrototypeDispose(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  struct : public Locals {
    PinnedValue<StringPrimitive> key;
    PinnedValue<Callable> returnFn;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // 2. Let return be ? GetMethod(O, "return").
  // The key must be a string, because a Proxy passes it to its `get` trap.
  lv.key = runtime.getPredefinedString(Predefined::returnStr);
  auto returnRes = getMethod(runtime, args.getThisHandle(), lv.key);
  if (LLVM_UNLIKELY(returnRes == ExecutionStatus::EXCEPTION))
    return ExecutionStatus::EXCEPTION;

  // 3. If return is not undefined, then perform ? Call(return, O).
  if (!(*returnRes)->isUndefined()) {
    lv.returnFn.castAndSetHermesValue<Callable>(returnRes->getHermesValue());
    if (LLVM_UNLIKELY(
            Callable::executeCall0(
                lv.returnFn, runtime, args.getThisHandle()) ==
            ExecutionStatus::EXCEPTION))
      return ExecutionStatus::EXCEPTION;
  }

  // 4. Return undefined.
  return HermesValue::encodeUndefinedValue();
}

} // namespace vm
} // namespace hermes
