/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xasync-generators -exec %s | %FileCheck --match-full-lines %s

// Each call of an async generator function reads the function's prototype
// property, however the function is called.

async function* ag() {
  yield 1;
}
var AsyncGeneratorPrototype = Object.getPrototypeOf(ag).prototype;
var replacement = {};

print("replaced prototype");
// CHECK-LABEL: replaced prototype
var before = ag();
ag.prototype = replacement;
print(Object.getPrototypeOf(ag()) === replacement);
// CHECK-NEXT: true
print(before instanceof ag);
// CHECK-NEXT: false

// The fallback is %AsyncGeneratorPrototype%.
print("not an object");
// CHECK-LABEL: not an object
ag.prototype = 1;
print(Object.getPrototypeOf(ag()) === AsyncGeneratorPrototype);
// CHECK-NEXT: true
ag.prototype = null;
print(Object.getPrototypeOf(ag()) === AsyncGeneratorPrototype);
// CHECK-NEXT: true

print("read after the parameters are initialized");
// CHECK-LABEL: read after the parameters are initialized
async function* order(a = (order.prototype = replacement)) {}
print(Object.getPrototypeOf(order()) === replacement);
// CHECK-NEXT: true

print("ways to call");
// CHECK-LABEL: ways to call
function callIt(f) {
  return f();
}
var f = async function* () {
  yield 1;
};
print(callIt(f) instanceof f);
// CHECK-NEXT: true
print(f.call(1) instanceof f);
// CHECK-NEXT: true
print(f.apply(1, []) instanceof f);
// CHECK-NEXT: true
print(f.bind(1)() instanceof f);
// CHECK-NEXT: true
print(Reflect.apply(f, 1, []) instanceof f);
// CHECK-NEXT: true
callIt(f).next().then((result) => print(result.value));
// CHECK-NEXT: 1
