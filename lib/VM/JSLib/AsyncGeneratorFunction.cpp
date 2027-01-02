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

void populateAsyncGeneratorFunctionPrototype(Runtime &runtime) {
  struct : public Locals {
    PinnedValue<StringPrimitive> str;
  } lv;
  LocalsRAII lraii(runtime, &lv);

  auto proto =
      Handle<JSObject>::vmcast(&runtime.asyncGeneratorFunctionPrototype);

  auto dpf = DefinePropertyFlags::getDefaultNewPropertyFlags();
  dpf.writable = 0;
  dpf.enumerable = 0;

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
}

} // namespace vm
} // namespace hermes
