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

// The objects that an async generator function creates inherit from its
// prototype property, which inherits from %AsyncGeneratorPrototype%.

async function* ag() {
  yield 1;
}
var AsyncGeneratorFunctionPrototype = Object.getPrototypeOf(ag);
var AsyncGeneratorPrototype = AsyncGeneratorFunctionPrototype.prototype;

function attributes(object, key) {
  var d = Object.getOwnPropertyDescriptor(object, key);
  return `${d.writable} ${d.enumerable} ${d.configurable}`;
}

print("objects");
// CHECK-LABEL: objects
print(ag() instanceof ag);
// CHECK-NEXT: true
print(Object.getPrototypeOf(ag()) === ag.prototype);
// CHECK-NEXT: true
ag.prototype.extra = function () {
  return this instanceof ag;
};
print(ag().extra());
// CHECK-NEXT: true
delete ag.prototype.extra;

print("ag.prototype");
// CHECK-LABEL: ag.prototype
print(attributes(ag, "prototype"));
// CHECK-NEXT: true false false
print(Object.getPrototypeOf(ag.prototype) === AsyncGeneratorPrototype);
// CHECK-NEXT: true
// Unlike for ordinary functions, there is no `constructor`.
print(Reflect.ownKeys(ag.prototype).length);
// CHECK-NEXT: 0

print("%AsyncGeneratorFunction.prototype%");
// CHECK-LABEL: %AsyncGeneratorFunction.prototype%
print(
  Object.getPrototypeOf(AsyncGeneratorFunctionPrototype) === Function.prototype,
);
// CHECK-NEXT: true
print(AsyncGeneratorPrototype.constructor === AsyncGeneratorFunctionPrototype);
// CHECK-NEXT: true
print(attributes(AsyncGeneratorFunctionPrototype, "prototype"));
// CHECK-NEXT: false false true
print(attributes(AsyncGeneratorFunctionPrototype, Symbol.toStringTag));
// CHECK-NEXT: false false true
print(Object.prototype.toString.call(ag));
// CHECK-NEXT: [object AsyncGeneratorFunction]

// All kinds of async generator functions are linked in the same way.
var object = {
  async *method() {},
  async *[Symbol.iterator]() {},
};
class C {
  async *method() {}
  static async *staticMethod() {}
  async *#privateMethod() {}
  getPrivateMethod() {
    return this.#privateMethod;
  }
}
var functions = {
  "function expression": async function* () {},
  "named function expression": async function* named() {},
  "object method": object.method,
  "computed method": object[Symbol.iterator],
  "class method": C.prototype.method,
  "static method": C.staticMethod,
  "private method": new C().getPrivateMethod(),
};
print("kinds of functions");
for (var [name, f] of Object.entries(functions)) {
  print(
    name,
    f() instanceof f,
    Object.getPrototypeOf(f) === AsyncGeneratorFunctionPrototype,
    Object.getPrototypeOf(f.prototype) === AsyncGeneratorPrototype,
  );
}
// CHECK-LABEL: kinds of functions
// CHECK-NEXT: function expression true true true
// CHECK-NEXT: named function expression true true true
// CHECK-NEXT: object method true true true
// CHECK-NEXT: computed method true true true
// CHECK-NEXT: class method true true true
// CHECK-NEXT: static method true true true
// CHECK-NEXT: private method true true true
