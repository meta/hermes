/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// The attributes of an existing property of a large built-in object, which has
// a hidden class of its own (a single-owner class), are changed. Fails if the
// change is lost, if it reaches another property, if it reorders the keys, or
// if an identical second change does anything.

function main() {
  function describe(o, name) {
    const d = Object.getOwnPropertyDescriptor(o, name);
    return [typeof d.value, d.writable, d.enumerable, d.configurable].join(" ");
  }

  function put(o, name) {
    "use strict";
    o[name] = 1;
  }

  function test(title, o, name, other) {
    print(title);
    const defineProperty = Object.defineProperty;
    for (let i = 0; i < 2; ++i) {
      defineProperty(o, name, {writable: false});
      print(name, describe(o, name));
      print(other, describe(o, other));
      try {
        put(o, name);
        print("no error");
      } catch (e) {
        print(e.name, e.message);
      }
      print(Reflect.ownKeys(o).map(String).join(" "));
    }
  }

  test("Object", Object, "keys", "values");
  test("Number.prototype", Number.prototype, "toFixed", "toString");
  print(Object.keys({a: 1}).join(), (1.25).toFixed(1));
}
main();

// The key lists are complete. Update them together with the count of the
// object's BuiltinObjectScope in lib/VM/JSLib/Object.cpp or Number.cpp.

// CHECK-LABEL: Object
// CHECK-NEXT: keys function false false true
// CHECK-NEXT: values function true false true
// CHECK-NEXT: TypeError Cannot assign to read-only property 'keys'
// CHECK-NEXT: length name prototype getPrototypeOf getOwnPropertyDescriptor getOwnPropertyDescriptors getOwnPropertyNames getOwnPropertySymbols groupBy hasOwn seal freeze fromEntries preventExtensions is isSealed isFrozen isExtensible keys values entries create defineProperty defineProperties assign setPrototypeOf
// CHECK-NEXT: keys function false false true
// CHECK-NEXT: values function true false true
// CHECK-NEXT: TypeError Cannot assign to read-only property 'keys'
// CHECK-NEXT: length name prototype getPrototypeOf getOwnPropertyDescriptor getOwnPropertyDescriptors getOwnPropertyNames getOwnPropertySymbols groupBy hasOwn seal freeze fromEntries preventExtensions is isSealed isFrozen isExtensible keys values entries create defineProperty defineProperties assign setPrototypeOf
// CHECK-NEXT: Number.prototype
// CHECK-NEXT: toFixed function false false true
// CHECK-NEXT: toString function true false true
// CHECK-NEXT: TypeError Cannot assign to read-only property 'toFixed'
// CHECK-NEXT: valueOf toString toLocaleString toFixed toExponential toPrecision constructor
// CHECK-NEXT: toFixed function false false true
// CHECK-NEXT: toString function true false true
// CHECK-NEXT: TypeError Cannot assign to read-only property 'toFixed'
// CHECK-NEXT: valueOf toString toLocaleString toFixed toExponential toPrecision constructor
// CHECK-NEXT: a 1.3
