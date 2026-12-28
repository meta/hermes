/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xhermes-internal-test-methods -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xhermes-internal-test-methods -O %s | %FileCheck --match-full-lines %s

// No index of a typed array whose buffer is detached is valid, so all numeric
// keys are absent, whatever the prototypes have.

"use strict";

var conversions = 0;
var value = {valueOf() { ++conversions; return 1; }};

Object.prototype[0] = Object.prototype["-0"] = "P";
for (var typed of [new Uint8Array(2), new BigInt64Array(2)]) {
  var child = Object.create(typed);
  HermesInternal.detachArrayBuffer(typed.buffer);
  for (var o of [typed, child])
    print(o[0], o["-0"], 0 in o, "-0" in o, delete o[0]);
  print(
    Reflect.defineProperty(typed, 0, {value: 1}),
    Reflect.defineProperty(typed, "-0", {value: 1}));
  // Only an assignment to the typed array itself converts the value.
  for (var o of [typed, child]) {
    for (var key of [0, "-0"]) {
      try {
        o[key] = value;
        print("ok", conversions);
      } catch (e) {
        print(e.name, conversions);
      }
    }
  }
  print(Reflect.ownKeys(typed).length, Reflect.ownKeys(child).length);
}
// CHECK: undefined undefined false false true
// CHECK-NEXT: undefined undefined false false true
// CHECK-NEXT: false false
// CHECK-NEXT: ok 1
// CHECK-NEXT: ok 2
// CHECK-NEXT: ok 2
// CHECK-NEXT: ok 2
// CHECK-NEXT: 0 0
// CHECK-NEXT: undefined undefined false false true
// CHECK-NEXT: undefined undefined false false true
// CHECK-NEXT: false false
// The value is a number, which does not convert to a BigInt.
// CHECK-NEXT: TypeError 3
// CHECK-NEXT: TypeError 4
// CHECK-NEXT: ok 4
// CHECK-NEXT: ok 4
// CHECK-NEXT: 0 0
