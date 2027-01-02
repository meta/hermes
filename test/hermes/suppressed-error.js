/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s
"use strict";

function dump(o) {
  for (var key of Reflect.ownKeys(o)) {
    if (key === "stack")
      continue;
    var {value, writable, enumerable, configurable} =
      Object.getOwnPropertyDescriptor(o, key);
    print(
      " ", key, typeof value, String(value).split("\n")[0],
      writable, enumerable, configurable);
  }
}

print("constructor");
// CHECK-LABEL: constructor
dump({__proto__: null, SuppressedError: SuppressedError.name});
// CHECK-NEXT:   SuppressedError string SuppressedError true true true
var desc = Object.getOwnPropertyDescriptor(globalThis, "SuppressedError");
print(desc.writable, desc.enumerable, desc.configurable);
// CHECK-NEXT: true false true
print(SuppressedError.length, Object.getPrototypeOf(SuppressedError) === Error);
// CHECK-NEXT: 3 true
desc = Object.getOwnPropertyDescriptor(SuppressedError, "prototype");
print(desc.writable, desc.enumerable, desc.configurable);
// CHECK-NEXT: false false false

print("prototype");
// CHECK-LABEL: prototype
var proto = SuppressedError.prototype;
print(Object.getPrototypeOf(proto) === Error.prototype);
// CHECK-NEXT: true
print(proto.constructor === SuppressedError, Error.isError(proto));
// CHECK-NEXT: true false
print(Reflect.ownKeys(proto).sort().join());
// CHECK-NEXT: constructor,message,name
for (var key of ["message", "name"]) {
  desc = Object.getOwnPropertyDescriptor(proto, key);
  print(key, JSON.stringify(desc));
}
// CHECK-NEXT: message {"value":"","writable":true,"enumerable":false,"configurable":true}
// CHECK-NEXT: name {"value":"SuppressedError","writable":true,"enumerable":false,"configurable":true}

print("instances");
// CHECK-LABEL: instances
// The properties are created in this order.
var e = new SuppressedError(1, "two", 3);
dump(e);
// CHECK-NEXT:   message string 3 true false true
// CHECK-NEXT:   error number 1 true false true
// CHECK-NEXT:   suppressed string two true false true
print(String(e), Error.isError(e), e instanceof SuppressedError);
// CHECK-NEXT: SuppressedError: 3 true true
print(e.stack.split("\n")[0]);
// CHECK-NEXT: SuppressedError: 3

// It works without `new`. There is no own `message` if it's undefined, but
// `error` and `suppressed` are always there.
e = SuppressedError();
print(e instanceof SuppressedError);
// CHECK-NEXT: true
dump(e);
// CHECK-NEXT:   error undefined undefined true false true
// CHECK-NEXT:   suppressed undefined undefined true false true
dump(SuppressedError(1, 2, null));
// CHECK-NEXT:   message string null true false true
// CHECK-NEXT:   error number 1 true false true
// CHECK-NEXT:   suppressed number 2 true false true

// Unlike the other errors, it has no options.
e = new SuppressedError(1, 2, "message", {get cause() { print("cause"); }});
print("cause" in e);
// CHECK-NEXT: false

print("order");
// CHECK-LABEL: order
// The prototype is read from new.target before the message is converted.
var newTarget = new Proxy(function () {}, {
  get(target, key) {
    print("get", key);
    return target[key];
  },
});
var message = {toString() { print("toString"); return "message"; }};
e = Reflect.construct(SuppressedError, [1, 2, message], newTarget);
// CHECK-NEXT: get prototype
// CHECK-NEXT: toString
print(Object.getPrototypeOf(e) === newTarget.prototype);
// CHECK-NEXT: get prototype
// CHECK-NEXT: true

for (let bad of [Symbol(), {toString() { throw new RangeError(); }}]) {
  try {
    new SuppressedError(1, 2, bad);
  } catch (e) {
    print(e.name);
  }
}
// CHECK-NEXT: TypeError
// CHECK-NEXT: RangeError

print("subclass");
// CHECK-LABEL: subclass
class Sub extends SuppressedError {
  constructor() {
    super("a", "b", "c");
  }
}
e = new Sub();
print(e instanceof Sub, e instanceof SuppressedError, Error.isError(e));
// CHECK-NEXT: true true true
print(e.error, e.suppressed, e.message);
// CHECK-NEXT: a b c

// new.target without a prototype object.
function NoPrototype() {}
NoPrototype.prototype = undefined;
e = Reflect.construct(SuppressedError, [], NoPrototype);
print(Object.getPrototypeOf(e) === SuppressedError.prototype);
// CHECK-NEXT: true
