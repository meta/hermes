/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

#ifndef HERMES_VM_JSCALLABLEPROXY_H
#define HERMES_VM_JSCALLABLEPROXY_H

#include "hermes/VM/Callable.h"
#include "hermes/VM/JSProxy.h"

namespace hermes {
namespace vm {

/// JSCallableProxy acts like both a Proxy and like a NativeFunction.
/// See JSProxy for more discussion.
class JSCallableProxy : public NativeFunction {
 public:
  friend void JSCallableProxyBuildMeta(
      const GCCell *cell,
      Metadata::Builder &mb);
  friend detail::ProxySlots &detail::slots(JSObject *selfHandle);

  static const CallableVTable vt;
  static constexpr CellKind getCellKind() {
    return CellKind::JSCallableProxyKind;
  }
  static bool classof(const GCCell *cell) {
    return cell->getKind() == CellKind::JSCallableProxyKind;
  }

  /// Create a callable proxy. \p hasConstruct is whether the target is a
  /// constructor, which decides whether the proxy has a [[Construct]] method
  /// for its whole life, even after it is revoked.
  static PseudoHandle<JSCallableProxy> create(
      Runtime &runtime,
      bool hasConstruct);

  void setTargetAndHandler(
      Runtime &runtime,
      Handle<JSObject> target,
      Handle<JSObject> handler);

  JSCallableProxy(
      Runtime &runtime,
      Handle<JSObject> parent,
      Handle<HiddenClass> clazz,
      bool hasConstruct)
      : NativeFunction(
            runtime,
            parent,
            clazz,
            Runtime::makeNullHandle<Environment>(),
            nullptr /* context */,
            &JSCallableProxy::_proxyNativeCall),
        hasConstruct_(hasConstruct) {}

  /// \return the target function of this proxy. Can be nullptr (in the case of
  /// a revoked proxy.)
  Callable *getTarget(PointerBase &runtime) const {
    return vmcast_or_null<Callable>(slots_.target.get(runtime));
  }

  /// \return whether this proxy has a [[Construct]] internal method.
  bool hasConstruct() const {
    return hasConstruct_;
  }

 private:
  static CallResult<HermesValue> _proxyNativeCall(void *, Runtime &runtime);

  detail::ProxySlots slots_;

  /// Whether the target was a constructor when the proxy was created.
  bool hasConstruct_;
};

} // namespace vm
} // namespace hermes

#endif // HERMES_VM_JSCALLABLEPROXY_H
