/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -O %s | %FileCheck --match-full-lines %s

var previousObj = null;
function checkTemplateObject(templateObj) {
  print(templateObj instanceof Object, templateObj == previousObj);
  previousObj = templateObj;
}

// Each tagged template site has its own template object, even when its
// strings match another site's.
checkTemplateObject``;
// CHECK: true false
checkTemplateObject`hello${1 + 1}world`;
// CHECK: true false
checkTemplateObject`hello${1 + 2}world`;
// CHECK: true false
checkTemplateObject`hello${1 + 1}world`;
// CHECK: true false
checkTemplateObject`hellowo${6}rld`;
// CHECK: true false
checkTemplateObject`hello\n${2}`;
// CHECK: true false
checkTemplateObject`hello\n${2}`;
// CHECK: true false

// The same site returns the same template object every time.
for (var i = 0; i < 3; ++i) checkTemplateObject`hello${i}world`;
// CHECK: true false
// CHECK: true true
// CHECK: true true
function site() {
  return checkTemplateObject`hello\n${2}`;
}
site();
site();
// CHECK: true false
// CHECK: true true

// IRGen emits loop tests and finally blocks more than once; every copy of a
// site still returns the site's template object.
function tag(t) {
  return t;
}
var seen = [];
var i = 0;
while (seen.push(tag`loop`) && i++ < 2);
print(seen[0] === seen[1], seen[1] === seen[2]);
// CHECK: true true
var last = [];
function fin(mode) {
  try {
    if (mode === 1) return;
    if (mode === 2) throw 0;
  } finally {
    last.push(tag`finally`);
  }
}
fin(0);
fin(1);
try {
  fin(2);
} catch (e) {}
print(last[0] === last[1], last[1] === last[2]);
// CHECK: true true
