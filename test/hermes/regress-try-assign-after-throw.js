/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// If an instruction throws before an assignment, the catch handler must see the
// old value of the variable. MovElimination used to write the new value directly
// into the variable, before the instruction that throws.

function thrower() { throw 1; }
function id(x) { return x; }

function simple(g, x) {
  let r = 1;
  try {
    const t = x * 2;
    g();
    r = t;
  } catch (e) {
    return r;
  }
  return -r;
}
print(simple(thrower, 21), simple(id, 21));
// CHECK: 1 -42

function load(g, o) {
  let r = 'old';
  try {
    const t = o.a;
    g();
    r = t;
  } catch (e) {}
  return r;
}
print(load(thrower, {a: 'new'}), load(id, {a: 'new'}));
// CHECK-NEXT: old new

// The variable is read only by the outer handler.
function outer(g, x) {
  let a = x + 1;
  try {
    try {
      const t = a * 2;
      g();
      a = t;
    } catch (e) {
      throw e;
    }
  } catch (e) {
    return a;
  }
  return -a;
}
print(outer(thrower, 3), outer(id, 3));
// CHECK-NEXT: 4 -8

// The instruction that throws is not a call.
function property(o) {
  let x = 1;
  try {
    const t = o.v * 3;
    o.a.b;
    x = t;
  } catch (e) {
    return x;
  }
  return -x;
}
print(property({v: 5}), property({v: 5, a: {}}));
// CHECK-NEXT: 1 -15
