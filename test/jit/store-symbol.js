/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// REQUIRES: jit

// Store symbols through the inline tiers for properties and elements, and read
// them back after a collection. With boxed doubles the JIT encodes a symbol
// inline. inline-store-shv-shapes.js covers every kind of value, but it does not
// run with the handle sanitizer, where a symbol is the only value besides a
// pointer that is still encoded inline.

function setProp(o, v) {
  o.p = v;
}
function setElem(a, i, v) {
  a[i] = v;
}

var o = {p: 0};
var a = [0, 0, 0, 0];
// A separate function, so that no register holds a symbol when gc() runs.
function fill() {
  for (var i = 0; i < 20; ++i) {
    setProp(o, Symbol('prop ' + i));
    setElem(a, i & 3, Symbol('elem ' + i));
  }
}
fill();
gc();

print(typeof o.p, String(o.p));
// CHECK: symbol Symbol(prop 19)
print(a.map(String).join());
// CHECK-NEXT: Symbol(elem 16),Symbol(elem 17),Symbol(elem 18),Symbol(elem 19)
