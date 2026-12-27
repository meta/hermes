/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

function NullX() {
  this.x = null;
}
function DeepX() {
  this.x = { b: { c: 42 }, fn() { return 99; } };
}
function TagCtor() {
  return function (strs, v) { return strs[0] + v; };
}
function TagReturningCtor() {
  return function (strs) {
    return function (n) { this.label = strs[0] + ':' + n; };
  };
}
function NestedCtor() {
  return function (v) { this.v = v; };
}
function ValueCtor(v) {
  this.v = v;
}

print('short-circuit-prop', new NullX().x?.b.c);
// CHECK: short-circuit-prop undefined
print('short-circuit-call', new NullX().x?.fn());
// CHECK-NEXT: short-circuit-call undefined
print('deep-prop', new DeepX().x?.b.c);
// CHECK-NEXT: deep-prop 42
print('deep-call', new DeepX().x?.fn());
// CHECK-NEXT: deep-call 99
print('tagged-template', new TagCtor()`val=${7}`);
// CHECK-NEXT: tagged-template val=7
print('new-tagged-template', new new TagReturningCtor()`tag`(5).label);
// CHECK-NEXT: new-tagged-template tag:5
print('nested-new', new new NestedCtor()(13).v);
// CHECK-NEXT: nested-new 13
print('paren-opt-new', new (new DeepX().x?.b && ValueCtor)(21).v);
// CHECK-NEXT: paren-opt-new 21

// Verify tagged-template call after `new F().prop` keeps the template's column
// in stack traces (not column 3 of `new`).
function Plain() {}
try {
  new Plain().missing`abc`;
} catch (e) {
  print('tag-loc', /:(\d+):(\d+)\)/.exec(e.stack)[2]);
}
// CHECK-NEXT: tag-loc 22
