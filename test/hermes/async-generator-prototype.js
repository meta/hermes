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

// The attributes, names and lengths of the properties of
// %AsyncGeneratorPrototype% and %AsyncIteratorPrototype%.

function dump(o) {
  for (var key of Reflect.ownKeys(o)) {
    var {value, writable, enumerable, configurable} =
      Object.getOwnPropertyDescriptor(o, key);
    print(
      String(key),
      writable,
      enumerable,
      configurable,
      typeof value === "function"
        ? `function ${value.name} ${value.length}`
        : typeof value === "object"
          ? Object.prototype.toString.call(value)
          : value,
    );
    if (typeof value === "function") {
      var error = "constructed";
      try {
        new value();
      } catch (e) {
        error = e.name;
      }
      print("  ", error, value.hasOwnProperty("prototype"));
    }
  }
}

async function* ag() {
  yield 1;
}
var it = ag();
var AsyncGeneratorPrototype = Object.getPrototypeOf(it);
while (!Object.hasOwn(AsyncGeneratorPrototype, "next"))
  AsyncGeneratorPrototype = Object.getPrototypeOf(AsyncGeneratorPrototype);
var AsyncIteratorPrototype = Object.getPrototypeOf(AsyncGeneratorPrototype);

print("AsyncGeneratorPrototype");
dump(AsyncGeneratorPrototype);
// CHECK-LABEL: AsyncGeneratorPrototype
// CHECK-NEXT: constructor false false true [object AsyncGeneratorFunction]
// CHECK-NEXT: next true false true function next 1
// CHECK-NEXT:    TypeError false
// CHECK-NEXT: return true false true function return 1
// CHECK-NEXT:    TypeError false
// CHECK-NEXT: throw true false true function throw 1
// CHECK-NEXT:    TypeError false
// CHECK-NEXT: Symbol(Symbol.toStringTag) false false true AsyncGenerator

print("AsyncIteratorPrototype");
dump(AsyncIteratorPrototype);
// CHECK-LABEL: AsyncIteratorPrototype
// CHECK-NEXT: Symbol(Symbol.asyncIterator) true false true function [Symbol.asyncIterator] 0
// CHECK-NEXT:    TypeError false
// CHECK-NEXT: Symbol(Symbol.asyncDispose) true false true function [Symbol.asyncDispose] 0
// CHECK-NEXT:    TypeError false

print(Object.getPrototypeOf(AsyncIteratorPrototype) === Object.prototype);
// CHECK-NEXT: true
print(Object.prototype.toString.call(it));
// CHECK-NEXT: [object AsyncGenerator]
print(it[Symbol.asyncIterator]() === it);
// CHECK-NEXT: true
print(AsyncIteratorPrototype[Symbol.asyncIterator].call(1));
// CHECK-NEXT: 1

// All async generators share the same prototype methods, and changes to them
// are visible in existing objects.
print((async function* () {})().next === it.next);
// CHECK-NEXT: true
AsyncIteratorPrototype.added = "added";
print(it.added);
// CHECK-NEXT: added
