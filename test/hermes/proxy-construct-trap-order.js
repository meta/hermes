/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// A Proxy's [[Construct]] looks up the construct trap first. Without a
// trap it is Construct(target, args, newTarget), so `this` is created as
// the target would create it.

var events = [];
function logGet(target, key) {
  events.push('get ' + String(key));
  return target[key];
}

// A trap that returns its own object reads no prototype.
var P = new Proxy(function () {}, {
  get: logGet,
  construct: function () {
    events.push('construct');
    return {};
  },
});
new P();
print(events.join(', '));
// CHECK: construct

// Nor through a separate proxy as newTarget.
events = [];
var NT = new Proxy(function () {}, {get: logGet});
Reflect.construct(P, [], NT);
print(events.join(', '));
// CHECK-NEXT: construct

// The trap lookup happens before any prototype read, even when it finds no
// trap.
events = [];
var Q = new Proxy(function () {}, {
  get construct() {
    events.push('trap lookup');
    return undefined;
  },
});
Reflect.construct(Q, [], NT);
print(events.join(', '));
// CHECK-NEXT: trap lookup, get prototype

// Without a trap, the object inherits from newTarget.prototype.
function T() {
  this.made = true;
}
var r = new (new Proxy(T, {}))();
print(Object.getPrototypeOf(r) === T.prototype, r.made);
// CHECK-NEXT: true true
function N() {}
r = Reflect.construct(new Proxy(T, {}), [], N);
print(Object.getPrototypeOf(r) === N.prototype, r.made);
// CHECK-NEXT: true true

// A bound target equal to newTarget is replaced by its own target
// (https://github.com/meta/hermes/issues/2356).
var B = T.bind();
r = Reflect.construct(new Proxy(B, {}), [], B);
print(Object.getPrototypeOf(r) === T.prototype, r.made);
// CHECK-NEXT: true true
var BB = B.bind();
r = Reflect.construct(new Proxy(BB, {}), [], BB);
print(Object.getPrototypeOf(r) === T.prototype);
// CHECK-NEXT: true
// new on the proxy passes the proxy as newTarget, whose "prototype" is the
// bound function's, which is undefined.
print(Object.getPrototypeOf(new (new Proxy(B, {}))()) === Object.prototype);
// CHECK-NEXT: true

// Nested proxies and built-in constructors.
r = new (new Proxy(new Proxy(T, {}), {}))();
print(Object.getPrototypeOf(r) === T.prototype, r.made);
// CHECK-NEXT: true true
r = new (new Proxy(Array, {}))(3);
print(Array.isArray(r), r.length);
// CHECK-NEXT: true 3

// A revoked proxy throws when its trap is looked up.
var rev = Proxy.revocable(T, {});
rev.revoke();
try {
  new rev.proxy();
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

// Revoking the proxy from the trap lookup leaves the construction to the
// target read before the lookup, which then reads "prototype" from the
// revoked proxy as newTarget, and throws.
var rev2 = Proxy.revocable(T, {
  get construct() {
    rev2.revoke();
    return undefined;
  },
});
try {
  new rev2.proxy();
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

// A get trap that revokes the proxy while "prototype" is read: the
// prototype is not an object, so GetFunctionRealm(newTarget) throws on the
// revoked proxy. Both for an ordinary and a native constructor target.
[function () {}, Array].forEach(function (T) {
  var h = Proxy.revocable(T, {
    get: function () {
      h.revoke();
    },
  });
  try {
    new h.proxy();
    print('returned');
  } catch (e) {
    print(e.name);
  }
});
// CHECK-NEXT: TypeError
// CHECK-NEXT: TypeError
