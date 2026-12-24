/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// Reflect.construct checks both constructors, then reads the argument list,
// and only then constructs, which reads newTarget.prototype.

var log = [];
function F(a, b) {
  log.push('called ' + a + ' ' + b);
}
var args = {
  get length() {
    log.push('length');
    return 2;
  },
  get 0() {
    log.push('0');
    return 'x';
  },
  get 1() {
    log.push('1');
    return 'y';
  },
};
var nt = new Proxy(F, {
  get: function (obj, key) {
    log.push(String(key));
    return obj[key];
  },
});
var r = Reflect.construct(F, args, nt);
print(log.join(', '));
// CHECK: length, 0, 1, prototype, called x y
print(Object.getPrototypeOf(r) === F.prototype);
// CHECK-NEXT: true

// A throwing length getter stops before the prototype is read.
log = [];
try {
  Reflect.construct(
    F,
    {
      get length() {
        log.push('length');
        throw new Error('boom');
      },
    },
    nt,
  );
} catch (e) {
  log.push(e.message);
}
print(log.join(', '));
// CHECK-NEXT: length, boom

// The constructor checks come before the argument list is read.
log = [];
function tryConstruct(t, nt) {
  try {
    Reflect.construct(t, args, nt);
  } catch (e) {
    log.push(e.name);
  }
}
tryConstruct(() => {}, F);
tryConstruct(F, () => {});
print(log.join(', '));
// CHECK-NEXT: TypeError, TypeError

// Results: an object returned by the constructor wins over `this`.
function G() {
  return {g: 1};
}
print(Reflect.construct(G, []).g);
// CHECK-NEXT: 1
function H(v) {
  this.v = v;
}
print(Reflect.construct(H, [5]).v);
// CHECK-NEXT: 5
print(Reflect.construct(Array, [3]).length);
// CHECK-NEXT: 3
var B = H.bind(null, 7);
var b = Reflect.construct(B, []);
print(b.v, Object.getPrototypeOf(b) === H.prototype);
// CHECK-NEXT: 7 true
