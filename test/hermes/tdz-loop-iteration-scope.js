/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xenable-tdz -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines --check-prefixes=CHECK,TDZ %s
// RUN: %hermes -Xenable-tdz -Xes6-block-scoping -O %s | %FileCheck --match-full-lines --check-prefixes=CHECK,TDZ %s
// RUN: %shermes -Xenable-tdz -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines --check-prefixes=CHECK,TDZ %s
// RUN: %hermes -Xes6-block-scoping -O0 %s | %FileCheck --match-full-lines --check-prefixes=CHECK,NOTDZ %s
// RUN: %hermes -Xes6-block-scoping -O %s | %FileCheck --match-full-lines --check-prefixes=CHECK,NOTDZ %s
// RUN: %shermes -Xes6-block-scoping -O -exec %s | %FileCheck --match-full-lines --check-prefixes=CHECK,NOTDZ %s

// Each iteration has its own variables, and a closure can read one before the
// loop assigns it. Without TDZ, that gives undefined.

function test(name, f) {
  try {
    print(name, f());
  } catch (e) {
    print(name, e.name);
  }
}

test('for-of', () => {
  for (const {a = (() => b)(), b} of [{b: 7}])
    return a;
});
// TDZ:for-of ReferenceError
// NOTDZ:for-of undefined

test('for-in', () => {
  for (const {a = (() => length)(), length} in {xyz: 1})
    return a;
});
// TDZ-NEXT:for-in ReferenceError
// NOTDZ-NEXT:for-in undefined

// The loop only assigns arrays to the variable.
test('rest', () => {
  for (const [a = (() => r)() === undefined, ...r] of [[]])
    return a;
});
// TDZ-NEXT:rest ReferenceError
// NOTDZ-NEXT:rest true

// The second iteration does not see the values of the first one.
test('second', () => {
  let s = '';
  for (const {a = (() => b)(), b} of [{a: 1, b: 2}, {b: 3}])
    s += a + b;
  return s;
});
// TDZ-NEXT:second ReferenceError
// NOTDZ-NEXT:second 3NaN

test('assigned', () => {
  let s = '';
  for (const {b, a = (() => b)()} of [{b: 2}, {b: 3}])
    s += a + b;
  return s;
});
// CHECK-NEXT:assigned 46

// A plain variable has a value before anything can read it.
test('plain', () => {
  let s = '', f = () => '';
  for (const x of ['a', 'b']) {
    s += f() + x;
    f = () => x;
  }
  return s + f();
});
// CHECK-NEXT:plain aabb

// The loop declares no variable.
test('no variable', () => {
  let x, f;
  for (x of [1, 2])
    f = () => x;
  return f();
});
// CHECK-NEXT:no variable 2

(async function () {
  for await (const {a = (() => b)(), b} of [{b: 7}])
    print('for-await', a);
})().catch((e) => print('for-await', e.name));
// TDZ-NEXT:for-await ReferenceError
// NOTDZ-NEXT:for-await undefined
