/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_RUNTIME_INLINE_H
#define HERMES_VM_RUNTIME_INLINE_H

#include "hermes/FrontEndDefs/Builtins.h"
#include "hermes/VM/Callable.h"
#include "hermes/VM/HiddenClass-inline.h"
#include "hermes/VM/Runtime.h"

namespace hermes {
namespace vm {

inline Callable *Runtime::getBuiltinCallable(unsigned builtinMethodID) {
  assert(
      builtinMethodID < BuiltinMethod::_count &&
      "out of bound builtinMethodID");
  return builtins_[builtinMethodID];
}

void Runtime::registerBuiltin(
    BuiltinMethod::Enum builtinIndex,
    Callable *builtin) {
  assert(builtins_[(size_t)builtinIndex] == nullptr && "Builtin already set");
  builtins_[(size_t)builtinIndex] = builtin;
}

void Runtime::overwriteBuiltinUnsafe(
    BuiltinMethod::Enum builtinIndex,
    Callable *builtin) {
  assert(builtin && "Builtin must be non-null");
  assert(
      builtinIndex < BuiltinMethod::_count && "out of bound BuiltinMethod ID");
  assert(builtins_[(size_t)builtinIndex] && "Builtin is not set");
  // All builtins invoked by CallBuiltin are NativeFunction.
  if (builtinIndex < BuiltinMethod::_firstJS) {
    assert(vmisa<NativeFunction>(builtin) && "NativeFunction expected");
  }
  builtins_[(size_t)builtinIndex] = builtin;
}

inline void Runtime::enqueueJob(Callable *job) {
  jobQueue_.push_back(job);
}

inline Handle<HiddenClass> Runtime::getHiddenClassForPrototype(
    JSObject *proto,
    Handle<HiddenClass> root) {
  assert(root && "root must be non-null");
  clazzForPrototypeTmp = HermesValue::encodeObjectValue(
      HiddenClass::updateObjectParent(root, *this, createPseudoHandle(proto)));
  return Handle<HiddenClass>::vmcast(&clazzForPrototypeTmp);
}

inline Handle<HiddenClass> Runtime::getLazyHiddenClassForPrototype(
    JSObject *proto) {
  const PinnedValue<HiddenClass> *clazz = &lazyObjectClass_;
  auto clazzWithNullObjParent = Handle<HiddenClass>::vmcast(clazz);
  if (!proto)
    return clazzWithNullObjParent;
  // The realm function prototypes have cached lazy classes, the same objects
  // the lookup below returns. A field is empty until initGlobalObject sets
  // it, so the null check covers functions created with these parents
  // before then; none are today. Store into clazzForPrototypeTmp like the
  // lookup, so the class an earlier call left there does not keep its
  // parent alive.
  // functionPrototype.get() is a NativeFunction *, which is not known to
  // convert to JSObject * here, so compare with functionPrototypeRawPtr.
  const PinnedValue<HiddenClass> *cached = nullptr;
  if (proto == functionPrototypeRawPtr)
    cached = &lazyFunctionClass_;
  else if (proto == generatorFunctionPrototype.get())
    cached = &lazyGeneratorFunctionClass_;
  else if (proto == asyncFunctionPrototype.get())
    cached = &lazyAsyncFunctionClass_;
  if (cached && cached->get()) {
    clazzForPrototypeTmp = HermesValue::encodeObjectValue(cached->get());
    return Handle<HiddenClass>::vmcast(&clazzForPrototypeTmp);
  }
  clazzForPrototypeTmp = HermesValue::encodeObjectValue(
      HiddenClass::updateObjectParent(
          clazzWithNullObjParent, *this, createPseudoHandle(proto)));
  return Handle<HiddenClass>::vmcast(&clazzForPrototypeTmp);
}

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_RUNTIME_INLINE_H
