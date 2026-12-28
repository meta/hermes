/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_BUILTINOBJECTSCOPE_H
#define HERMES_VM_BUILTINOBJECTSCOPE_H

#include "hermes/VM/Handle.h"
#include "hermes/VM/JSObject.h"

namespace hermes {
namespace vm {

/// While an instance exists, the object is a dictionary with a property
/// map and slot storage sized for \p count more properties; when it is
/// destroyed, the object's class is published as a single-owner class, or,
/// if the object has more than HiddenClass::kDictionaryThreshold properties,
/// stays a cacheable dictionary. A count that is too small only costs
/// reallocations, but fails an assertion.
/// Scopes on different objects may nest and overlap.
/// See doc/superpowers/specs/2026-12-19-builtin-single-owner-classes-design.md.
class BuiltinObjectScope {
 public:
  /// Whether \p count is the exact number of properties added inside
  /// the scope or an upper bound.
  enum class Count { Exact, AtMost };

  /// Open a scope on \p obj. A lazy object is initialized first; the
  /// properties that defines are not part of \p count.
  /// \param obj must stay valid for the lifetime of the scope: a
  ///   Runtime field or a PinnedValue declared before the scope.
  /// \param count the number of properties the object gains in the scope.
  /// \pre the class of \p obj is not a dictionary, typed or single-owner, and
  ///   \p obj is not a proxy or a host object.
  /// \pre the indirect property storage of \p obj, if any, holds at most
  ///   total - JSObject::DIRECT_PROPERTY_SLOTS elements, where total is the
  ///   property count of its class plus \p count. An object created with an
  ///   explicit property count larger than that breaks this.
  inline BuiltinObjectScope(
      Runtime &runtime,
      Handle<JSObject> obj,
      unsigned count,
      Count kind = Count::Exact);

  /// Close the scope. Does not allocate.
  inline ~BuiltinObjectScope();

  /// Not copyable: a scope is closed once.
  BuiltinObjectScope(const BuiltinObjectScope &) = delete;
  /// Not assignable, for the same reason.
  void operator=(const BuiltinObjectScope &) = delete;

 private:
  /// The runtime \c obj_ belongs to.
  Runtime &runtime_;
  /// The object under construction.
  Handle<JSObject> obj_;
#ifndef NDEBUG
  /// The property count the object's class must have, or must not exceed, when
  /// the scope is closed.
  unsigned expectedProperties_;
  /// How \c expectedProperties_ is checked.
  Count kind_;
#endif
};

inline BuiltinObjectScope::BuiltinObjectScope(
    Runtime &runtime,
    Handle<JSObject> obj,
    unsigned count,
    Count kind)
    : runtime_(runtime), obj_(obj) {
  unsigned initialProperties =
      JSObject::beginBuiltinConstruction(obj, runtime, count);
  (void)initialProperties;
#ifndef NDEBUG
  expectedProperties_ = initialProperties + count;
  kind_ = kind;
#endif
}

inline BuiltinObjectScope::~BuiltinObjectScope() {
#ifndef NDEBUG
  unsigned numProperties = obj_->getClass(runtime_)->getNumProperties();
  assert(
      (kind_ == Count::Exact ? numProperties == expectedProperties_
                             : numProperties <= expectedProperties_) &&
      "wrong property count given to BuiltinObjectScope");
#endif
  JSObject::endBuiltinConstruction(obj_, runtime_);
}

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_BUILTINOBJECTSCOPE_H
