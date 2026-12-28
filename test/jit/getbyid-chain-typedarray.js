/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 %s | %FileCheck --match-full-lines %s
// REQUIRES: jit

// The search for a numeric index, such as NaN, ends at a typed array, so a site
// must not record a chain entry whose path goes through one. Without that rule,
// the reads return "P" once the site is recompiled.
function getOwn(o) {
  return o.NaN;
}
function getInherited(o) {
  return o.NaN;
}
function getPlain(o) {
  return o.NaN;
}
function getOther(o) {
  return o.other;
}

function count(f, o, expected) {
  var n = 0;
  for (var i = 0; i < 100; ++i)
    if (f(o) === expected)
      ++n;
  return n;
}

Object.prototype.NaN = 'P';
Object.prototype.other = 'Q';
var typed = new Uint8Array(1);
print(count(getOwn, typed, undefined));
// CHECK: 100
print(count(getInherited, Object.create(typed), undefined));
// CHECK-NEXT: 100
print(count(getPlain, Object.create(Object.create({})), 'P'));
// CHECK-NEXT: 100
print(count(getOther, Object.create(typed), 'Q'));
// CHECK-NEXT: 100

// A typed array that enters a chain which was recorded already.
function getLater(o) {
  return o.NaN;
}
var middle = {};
var bottom = Object.create(Object.create(middle));
print(count(getLater, bottom, 'P'));
// CHECK-NEXT: 100
Object.setPrototypeOf(middle, typed);
print(count(getLater, bottom, undefined));
// CHECK-NEXT: 100
