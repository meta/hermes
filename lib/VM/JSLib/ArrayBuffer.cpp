/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

//===----------------------------------------------------------------------===//
/// \file
/// ES6 24.1 ArrayBuffer
//===----------------------------------------------------------------------===//
#include "JSLibInternal.h"

#include "hermes/VM/BuiltinObjectScope.h"
#include "hermes/VM/JSArrayBuffer.h"
#include "hermes/VM/JSDataView.h"
#include "hermes/VM/JSTypedArray.h"
#include "hermes/VM/Operations.h"
#include "hermes/VM/StringPrimitive.h"

namespace hermes {
namespace vm {

using std::max;
using std::min;

/// @name Implementation
/// @{

HermesValue createArrayBufferConstructor(Runtime &runtime) {
  auto arrayBufferPrototype =
      Handle<JSObject>::vmcast(&runtime.arrayBufferPrototype);

  struct : public Locals {
    PinnedValue<NativeConstructor> cons;
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  BuiltinObjectScope protoScope{runtime, arrayBufferPrototype, 5};

  defineSystemConstructor(
      runtime,
      Predefined::getSymbolID(Predefined::ArrayBuffer),
      arrayBufferConstructor,
      arrayBufferPrototype,
      1,
      lv.cons);

  // ArrayBuffer.prototype.xxx() methods.
  defineAccessor(
      protoScope,
      Predefined::getSymbolID(Predefined::byteLength),
      nullptr,
      arrayBufferPrototypeByteLength,
      nullptr,
      false,
      true);
  defineAccessor(
      protoScope,
      Predefined::getSymbolID(Predefined::detached),
      nullptr,
      arrayBufferPrototypeDetached,
      nullptr,
      false,
      true);
  defineMethod(
      protoScope,
      Predefined::getSymbolID(Predefined::slice),
      nullptr,
      arrayBufferPrototypeSlice,
      2);
  defineMethod(
      runtime,
      arrayBufferPrototype,
      Predefined::getSymbolID(Predefined::transfer),
      nullptr,
      arrayBufferPrototypeTransfer,
      0);
  defineMethod(
      runtime,
      arrayBufferPrototype,
      Predefined::getSymbolID(Predefined::transferToFixedLength),
      nullptr,
      arrayBufferPrototypeTransferToFixedLength,
      0);

  auto dpf = DefinePropertyFlags::getDefaultNewPropertyFlags();
  dpf.writable = 0;
  dpf.enumerable = 0;
  lv.str = runtime.getPredefinedString(Predefined::ArrayBuffer);
  defineProperty(
      protoScope,
      Predefined::getSymbolID(Predefined::SymbolToStringTag),
      lv.str,
      dpf);

  // ArrayBuffer.xxx() methods.
  defineMethod(
      runtime,
      lv.cons,
      Predefined::getSymbolID(Predefined::isView),
      nullptr,
      arrayBufferIsView,
      1);

  return lv.cons.getHermesValue();
}

CallResult<HermesValue> arrayBufferConstructor(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  // 1. If NewTarget is undefined, throw a TypeError exception.
  if (!args.isConstructorCall()) {
    return runtime.raiseTypeError(
        "ArrayBuffer() called in function context instead of constructor");
  }
  struct : public Locals {
    PinnedValue<JSObject> selfParent;
    PinnedValue<JSArrayBuffer> self;
  } lv;
  LocalsRAII lraii(runtime, &lv);
  if (LLVM_LIKELY(
          args.getNewTarget().getRaw() ==
          runtime.arrayBufferConstructor.getHermesValue().getRaw())) {
    lv.selfParent = runtime.arrayBufferPrototype;
  } else {
    CallResult<PseudoHandle<JSObject>> thisParentRes =
        NativeConstructor::parentForNewThis_RJS(
            runtime,
            Handle<Callable>::vmcast(&args.getNewTarget()),
            runtime.arrayBufferPrototype);
    if (LLVM_UNLIKELY(thisParentRes == ExecutionStatus::EXCEPTION)) {
      return ExecutionStatus::EXCEPTION;
    }
    lv.selfParent = std::move(*thisParentRes);
  }
  lv.self = JSArrayBuffer::create(runtime, lv.selfParent);

  auto length = args.getArgHandle(0);

  // 2. Let byteLength be ToIndex(length).
  auto res = toIndex(runtime, length);
  if (res == ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  uint64_t byteLength = res->getNumberAs<uint64_t>();

  // 3. Return AllocateArrayBuffer(NewTarget, byteLength).
  // This object should not have been initialized yet, ensure this is true
  assert(
      !lv.self->attached() &&
      "A new array buffer should not have an existing buffer");
  if (byteLength > std::numeric_limits<JSArrayBuffer::size_type>::max()) {
    // On a non-64-bit platform and requested a buffer size greater than
    // this platform's size type can hold
    return runtime.raiseRangeError("Too large of a byteLength requested");
  }
  if (JSArrayBuffer::createDataBlock(runtime, lv.self, byteLength) ==
      ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  return lv.self.getHermesValue();
}

CallResult<HermesValue> arrayBufferIsView(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  // 1. If Type(arg) is not Object, return false.
  // 2. If arg has a [[ViewedArrayBuffer]] internal slot, return true.
  // 3. Return false.
  return HermesValue::encodeBoolValue(
      vmisa<JSTypedArrayBase>(args.getArg(0)) ||
      vmisa<JSDataView>(args.getArg(0)));
}

CallResult<HermesValue> arrayBufferPrototypeByteLength(
    void *,
    Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto self = args.dyncastThis<JSArrayBuffer>();
  if (!self) {
    return runtime.raiseTypeError(
        "byteLength called on a non ArrayBuffer object");
  }
  return HermesValue::encodeTrustedNumberValue(self->size());
}

CallResult<HermesValue> arrayBufferPrototypeDetached(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto self = args.dyncastThis<JSArrayBuffer>();
  if (!self) {
    return runtime.raiseTypeError(
        "detached called on a non ArrayBuffer object");
  }
  return HermesValue::encodeBoolValue(!self->attached());
}

CallResult<HermesValue> arrayBufferPrototypeSlice(void *, Runtime &runtime) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  auto start = args.getArgHandle(0);
  auto end = args.getArgHandle(1);
  // 1. Let O be the this value.
  auto self = args.dyncastThis<JSArrayBuffer>();
  // 2. If Type(O) is not Object, throw a TypeError exception.
  // 3. If O does not have an [[ArrayBufferData]] internal slot, throw a
  // TypeError exception. 4. If IsDetachedBuffer(O) is true, throw a TypeError
  // exception.
  if (!self) {
    return runtime.raiseTypeError(
        "Called ArrayBuffer.prototype.slice on a non-ArrayBuffer");
  }

  struct : public Locals {
    PinnedValue<JSArrayBuffer> newBuf;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // 5. Let len be the value of O’s [[ArrayBufferByteLength]] internal slot.
  double len = self->size();
  // 6. Let relativeStart be ToIntegerOrInfinity(start).
  auto intRes = toIntegerOrInfinity(runtime, start);
  if (intRes == ExecutionStatus::EXCEPTION) {
    // 7. ReturnIfAbrupt(relativeStart).
    return ExecutionStatus::EXCEPTION;
  }
  double relativeStart = intRes->getNumber();
  // 8. If relativeStart < 0, let first be max((len + relativeStart),0); else
  // let first be min(relativeStart, len).
  double first = relativeStart < 0 ? max(len + relativeStart, 0.0)
                                   : min(relativeStart, len);
  // 9. If end is undefined, let relativeEnd be len; else let relativeEnd be
  // ToIntegerOrInfinity(end).
  double relativeEnd;
  if (end->isUndefined()) {
    relativeEnd = len;
  } else {
    intRes = toIntegerOrInfinity(runtime, end);
    if (intRes == ExecutionStatus::EXCEPTION) {
      // 10. ReturnIfAbrupt(relativeEnd).
      return ExecutionStatus::EXCEPTION;
    }
    relativeEnd = intRes->getNumber();
  }
  // 11. If relativeEnd < 0, let final be max((len + relativeEnd),0); else let
  // final be min(relativeEnd, len).
  // NOTE: final is a keyword
  double finale =
      relativeEnd < 0 ? max(len + relativeEnd, 0.0) : min(relativeEnd, len);
  // 12. Let newLen be max(final-first,0).
  double newLen = max(finale - first, 0.0);
  // Reduce the doubles to integers for addition and creation
  JSArrayBuffer::size_type first_int = first;
  JSArrayBuffer::size_type newLen_int = newLen;
  // 13. Let ctor be SpeciesConstructor(O, %ArrayBuffer%).
  // 14. ReturnIfAbrupt(ctor).
  // 15. Let new be Construct(ctor, «newLen»).
  // 16. ReturnIfAbrupt(new).

  lv.newBuf.castAndSetHermesValue<JSArrayBuffer>(
      JSArrayBuffer::create(
          runtime, Handle<JSObject>::vmcast(&runtime.arrayBufferPrototype))
          .getHermesValue());

  if (JSArrayBuffer::createDataBlock(runtime, lv.newBuf, newLen_int) ==
      ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  // 17. If new does not have an [[ArrayBufferData]] internal slot, throw a
  // TypeError exception.
  // 18. If IsDetachedBuffer(new) is true, throw a TypeError exception.
  // 19. If SameValue(new, O) is true, throw a TypeError exception.
  // 20. If the value of new’s [[ArrayBufferByteLength]] internal
  // slot < newLen, throw a TypeError exception.
  // 21. NOTE: Side-effects of the above steps may have detached O.
  // 22. If IsDetachedBuffer(O) is true, throw a TypeError exception.
  if (!self->attached() || !lv.newBuf->attached()) {
    return runtime.raiseTypeError("Cannot split with detached ArrayBuffers");
  }

  // 23. Let fromBuf be the value of O’s [[ArrayBufferData]] internal slot.
  // 24. Let toBuf be the value of new’s [[ArrayBufferData]] internal slot.
  // 25. Perform CopyDataBlockBytes(toBuf, 0, fromBuf, first, newLen).
  JSArrayBuffer::copyDataBlockBytes(
      runtime, *lv.newBuf, 0, *self, first_int, newLen_int);
  // 26. Return new.
  return lv.newBuf.getHermesValue();
}

/// ES2024 25.1.3.14 ArrayBufferCopyAndDetach(arrayBuffer, newLength,
/// preserveResizability), for the this value and the first argument of the
/// current frame. ArrayBuffers are never resizable, so there is no
/// resizability to preserve: transfer and transferToFixedLength do the same.
/// \p name is the name of the method, for the messages of errors.
static CallResult<HermesValue> arrayBufferCopyAndDetach(
    Runtime &runtime,
    const char *name) {
  NativeArgs args = runtime.getCurrentFrame().getNativeArgs();
  // 1. Perform ? RequireInternalSlot(arrayBuffer, [[ArrayBufferData]]).
  // 2. If IsSharedArrayBuffer(arrayBuffer) is true, throw a TypeError
  // exception.
  auto self = args.dyncastThis<JSArrayBuffer>();
  if (!self) {
    return runtime.raiseTypeError(
        TwineChar16("Called ArrayBuffer.prototype.") + name +
        " on a non-ArrayBuffer");
  }

  struct : public Locals {
    PinnedValue<JSArrayBuffer> newBuf;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  // 3. If newLength is undefined, then
  //   a. Let newByteLength be arrayBuffer.[[ArrayBufferByteLength]].
  // 4. Else,
  //   a. Let newByteLength be ? ToIndex(newLength).
  uint64_t newByteLength = self->size();
  if (!args.getArg(0).isUndefined()) {
    auto res = toIndex(runtime, args.getArgHandle(0));
    if (res == ExecutionStatus::EXCEPTION) {
      return ExecutionStatus::EXCEPTION;
    }
    newByteLength = res->getNumberAs<uint64_t>();
  }
  // 5. If IsDetachedBuffer(arrayBuffer) is true, throw a TypeError exception.
  // The conversion of newLength may have detached it.
  if (!self->attached()) {
    return runtime.raiseTypeError(
        TwineChar16("Cannot ") + name + " a detached ArrayBuffer");
  }
  // 9. Let newBuffer be ? AllocateArrayBuffer(%ArrayBuffer%, newByteLength,
  // newMaxByteLength).
  if (newByteLength > std::numeric_limits<JSArrayBuffer::size_type>::max()) {
    return runtime.raiseRangeError("Too large of a byteLength requested");
  }
  lv.newBuf.castAndSetHermesValue<JSArrayBuffer>(
      JSArrayBuffer::create(
          runtime, Handle<JSObject>::vmcast(&runtime.arrayBufferPrototype))
          .getHermesValue());
  if (JSArrayBuffer::createDataBlock(runtime, lv.newBuf, newByteLength) ==
      ExecutionStatus::EXCEPTION) {
    return ExecutionStatus::EXCEPTION;
  }
  // 10. Let copyLength be min(newByteLength,
  // arrayBuffer.[[ArrayBufferByteLength]]).
  // 11. Let fromBlock be arrayBuffer.[[ArrayBufferData]].
  // 12. Let toBlock be newBuffer.[[ArrayBufferData]].
  // 13. Perform CopyDataBlockBytes(toBlock, 0, fromBlock, 0, copyLength).
  // 14. NOTE: Neither creation of the new Data Block nor copying from the old
  // Data Block are observable.
  JSArrayBuffer::size_type copyLength =
      min<uint64_t>(newByteLength, self->size());
  if (copyLength > 0) {
    JSArrayBuffer::copyDataBlockBytes(
        runtime, *lv.newBuf, 0, *self, 0, copyLength);
  }
  // 15. Perform ! DetachArrayBuffer(arrayBuffer).
  JSArrayBuffer::detach(runtime, self);
  // 16. Return newBuffer.
  return lv.newBuf.getHermesValue();
}

/// ES2024 25.1.6.8 ArrayBuffer.prototype.transfer([newLength])
CallResult<HermesValue> arrayBufferPrototypeTransfer(void *, Runtime &runtime) {
  return arrayBufferCopyAndDetach(runtime, "transfer");
}

/// ES2024 25.1.6.9 ArrayBuffer.prototype.transferToFixedLength([newLength])
CallResult<HermesValue> arrayBufferPrototypeTransferToFixedLength(
    void *,
    Runtime &runtime) {
  return arrayBufferCopyAndDetach(runtime, "transferToFixedLength");
}
/// @}
} // namespace vm
} // namespace hermes
