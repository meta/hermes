/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xasync-generators -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xasync-generators -Od -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --match-full-lines %s

'use strict';

// A method that is an async generator is no constructor.

const object = {
  async *method() { yield 1; },
  async *called() { yield 2; },
};
class C {
  async *method() { yield 3; }
  static async *method() { yield 4; }
}

function construct(name, F) {
  try {
    new F();
    print(name, 'constructed');
  } catch (e) {
    print(name, e.name);
  }
}

construct('object', object.method);
// CHECK: object TypeError
construct('class', C.prototype.method);
// CHECK-NEXT: class TypeError
construct('static', C.method);
// CHECK-NEXT: static TypeError

(async function () {
  for await (const value of object.called()) print(value);
// CHECK-NEXT: 2
  construct('after a call', object.called);
// CHECK-NEXT: after a call TypeError
  for await (const value of new C().method()) print(value);
// CHECK-NEXT: 3
  for await (const value of C.method()) print(value);
// CHECK-NEXT: 4
})();
