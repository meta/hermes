/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xhermes-internal-test-methods %s | %FileCheck --match-full-lines %s

// Object.seal and Object.freeze throw on a TypedArray with elements, after
// making it non-extensible. Empty and detached TypedArrays have no elements,
// so they can be sealed and frozen.

function test(name, fn) {
  var ta = new Uint8Array([1, 2]);
  ta.x = 1;
  try {
    fn(ta);
    print(name, 'no exception');
  } catch (e) {
    print(name, e.name);
  }
  ta[0] = 5;
  ta.x = 2;
  ta.y = 3;
  print(
    Object.isExtensible(ta),
    Object.isSealed(ta),
    Object.isFrozen(ta),
    ta[0],
    ta.x,
    ta.y,
    JSON.stringify(Object.getOwnPropertyDescriptor(ta, 'x')),
  );
}

test('seal', Object.seal);
// CHECK: seal TypeError
// CHECK-NEXT: false false false 5 2 undefined {"value":2,"writable":true,"enumerable":true,"configurable":true}
test('freeze', Object.freeze);
// CHECK-NEXT: freeze TypeError
// CHECK-NEXT: false false false 5 2 undefined {"value":2,"writable":true,"enumerable":true,"configurable":true}

var empty = new Float64Array(0);
Object.freeze(empty);
print(Object.isFrozen(empty), Object.isSealed(empty));
// CHECK-NEXT: true true

var detached = new Int32Array(4);
HermesInternal.detachArrayBuffer(detached.buffer);
Object.seal(detached);
print(Object.isSealed(detached), Object.isFrozen(detached));
// CHECK-NEXT: true true
Object.freeze(detached);
print(Object.isFrozen(detached));
// CHECK-NEXT: true

// Reflect.ownKeys lists indices before named properties, so the named
// property must still be configurable after the failed seal.
var ta2 = new Uint8Array(1);
ta2.z = 1;
try {
  Object.seal(ta2);
} catch (e) {}
print(delete ta2.z, ta2.z);
// CHECK-NEXT: true undefined
