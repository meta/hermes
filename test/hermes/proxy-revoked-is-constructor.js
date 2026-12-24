/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// A Proxy has [[Construct]] if its target was a constructor when the proxy
// was created. Revoking the proxy does not take it away.

// Array.of constructs its result with `this` if IsConstructor(this). A
// revoked proxy then throws from its [[Construct]]; a non-constructor makes
// Array.of create a plain array.
function isCtor(f) {
  try {
    Array.of.call(f);
    return false;
  } catch (e) {
    return e instanceof TypeError;
  }
}

var calls = 0;
var target = new Proxy(function () {}, {
  construct: function () {
    calls++;
    return {};
  },
});
var pair = Proxy.revocable(function () {}, {});
pair.revoke();
var r = 'returned';
try {
  Reflect.construct(target, [], pair.proxy);
} catch (e) {
  r = e.name;
}
print(r, calls);
// CHECK: returned 1

print(isCtor(pair.proxy));
// CHECK-NEXT: true

// A revoked proxy of a non-constructor is still not a constructor.
var arrow = Proxy.revocable(() => {}, {});
print(isCtor(arrow.proxy));
// CHECK-NEXT: false
arrow.revoke();
print(isCtor(arrow.proxy));
// CHECK-NEXT: false

// A proxy whose target was already revoked.
var inner = Proxy.revocable(function () {}, {});
inner.revoke();
print(isCtor(new Proxy(inner.proxy, {})));
// CHECK-NEXT: true

// A bound function of a proxy revoked after binding.
var later = Proxy.revocable(function () {}, {});
var bound = later.proxy.bind();
later.revoke();
print(isCtor(bound));
// CHECK-NEXT: true

// Constructing a revoked proxy still throws, from the proxy itself.
try {
  new pair.proxy();
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError
