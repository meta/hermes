/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// An array destructuring rest element defines its elements, so accessors on
// Array.prototype do not intercept them.

var setterCalls = 0;
Object.defineProperty(Array.prototype, 1, {
  get() {
    return 'g';
  },
  set(v) {
    ++setterCalls;
  },
  configurable: true,
});

function* gen() {
  yield 10;
  yield 20;
  yield 30;
  yield 40;
}

var [first, ...rest] = gen();
print(JSON.stringify(rest), rest.hasOwnProperty(1), setterCalls);
// CHECK: [20,30,40] true 0

var rest2;
[first, ...rest2] = gen();
print(JSON.stringify(rest2), rest2.hasOwnProperty(1), setterCalls);
// CHECK-NEXT: [20,30,40] true 0

delete Array.prototype[1];
