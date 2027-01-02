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

// Symbol.dispose, Symbol.asyncDispose and Iterator.prototype[Symbol.dispose].

print("symbols");
// CHECK-LABEL: symbols
for (var name of ["dispose", "asyncDispose"]) {
  var desc = Object.getOwnPropertyDescriptor(Symbol, name);
  print(typeof desc.value, desc.writable, desc.enumerable, desc.configurable);
  print(desc.value.toString(), desc.value.description);
  print(Symbol.keyFor(desc.value), desc.value === Symbol.for("Symbol." + name));
}
// CHECK-NEXT: symbol false false false
// CHECK-NEXT: Symbol(Symbol.dispose) Symbol.dispose
// CHECK-NEXT: undefined false
// CHECK-NEXT: symbol false false false
// CHECK-NEXT: Symbol(Symbol.asyncDispose) Symbol.asyncDispose
// CHECK-NEXT: undefined false

print("method");
// CHECK-LABEL: method
var desc = Object.getOwnPropertyDescriptor(Iterator.prototype, Symbol.dispose);
var dispose = desc.value;
print(desc.writable, desc.enumerable, desc.configurable);
// CHECK-NEXT: true false true
print(JSON.stringify(Object.getOwnPropertyDescriptor(dispose, "name")));
// CHECK-NEXT: {"value":"[Symbol.dispose]","writable":false,"enumerable":false,"configurable":true}
print(JSON.stringify(Object.getOwnPropertyDescriptor(dispose, "length")));
// CHECK-NEXT: {"value":0,"writable":false,"enumerable":false,"configurable":true}
print(dispose.hasOwnProperty("prototype"));
// CHECK-NEXT: false
print(Object.getPrototypeOf(dispose) === Function.prototype);
// CHECK-NEXT: true
print([].values()[Symbol.dispose] === dispose);
// CHECK-NEXT: true

function attempt(f) {
  try {
    print("returned", f());
  } catch (e) {
    print("threw", e instanceof Error ? e.name : e);
  }
}
attempt(() => new dispose());
// CHECK-NEXT: threw TypeError

print("calls");
// CHECK-LABEL: calls
// The result of `return` is ignored, and it gets no arguments.
var it = {
  __proto__: Iterator.prototype,
  return() {
    print("return", this === it, arguments.length);
    return 1;
  },
};
attempt(() => it[Symbol.dispose](1, 2));
// CHECK-NEXT: return true 0
// CHECK-NEXT: returned undefined

// A missing `return` is fine.
for (let value of [undefined, null])
  attempt(() => dispose.call({return: value}));
// CHECK-NEXT: returned undefined
// CHECK-NEXT: returned undefined
attempt(() => dispose.call({}));
// CHECK-NEXT: returned undefined

// Errors.
attempt(() => dispose.call({return: 1}));
// CHECK-NEXT: threw TypeError
attempt(() => dispose.call({get return() { throw "getter"; }}));
// CHECK-NEXT: threw getter
attempt(() => dispose.call({return() { throw "method"; }}));
// CHECK-NEXT: threw method
attempt(() => dispose.call(undefined));
// CHECK-NEXT: threw TypeError
attempt(() => dispose.call(null));
// CHECK-NEXT: threw TypeError

// A primitive `this` isn't boxed for the getter or the method.
Object.defineProperty(Number.prototype, "return", {
  configurable: true,
  get() {
    print("getter", typeof this);
    return function () { print("method", typeof this); };
  },
});
attempt(() => dispose.call(1));
// CHECK-NEXT: getter number
// CHECK-NEXT: method number
// CHECK-NEXT: returned undefined

// A Proxy gets the key as a string, as the receiver or as a prototype.
var proxy = new Proxy({}, {
  get(target, key, receiver) {
    print("get", typeof key, String(key), receiver === proxy);
    if (key === "return")
      return function () { print("closed", this === receiver); };
  },
});
attempt(() => dispose.call(proxy));
// CHECK-NEXT: get string return true
// CHECK-NEXT: closed true
// CHECK-NEXT: returned undefined
attempt(() => dispose.call(Object.create(proxy)));
// CHECK-NEXT: get string return false
// CHECK-NEXT: closed true
// CHECK-NEXT: returned undefined

// It closes a generator.
function* gen() {
  try {
    yield 1;
  } finally {
    print("finally");
  }
}
var g = gen();
g.next();
g[Symbol.dispose]();
// CHECK-NEXT: finally
print(g.next().done);
// CHECK-NEXT: true
