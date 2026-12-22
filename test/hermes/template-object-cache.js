/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec -O %s | %FileCheck --match-full-lines %s

// ES2018+ GetTemplateObject caches per syntactic call site, not by raw string
// content.

function id(templateObj) {
  return templateObj;
}

// Same syntactic site evaluated repeatedly returns the exact same object.
function sameSite(x) {
  return id`hello${x}world`;
}
print(sameSite(1) instanceof Object, sameSite(1) === sameSite(2));
// CHECK: true true

var loopObjs = [];
for (var i = 0; i < 3; ++i) {
  loopObjs.push(id`loop${i}`);
}
print(loopObjs[0] === loopObjs[1], loopObjs[1] === loopObjs[2]);
// CHECK-NEXT: true true

// Each tagged template site has its own template object, even when its
// strings match another site's.
var previousObj = null;
function checkTemplateObject(templateObj) {
  print(templateObj instanceof Object, templateObj === previousObj);
  previousObj = templateObj;
}

checkTemplateObject``;
// CHECK-NEXT: true false
checkTemplateObject`hello${1 + 1}world`;
// CHECK-NEXT: true false
checkTemplateObject`hello${1 + 2}world`;
// CHECK-NEXT: true false
checkTemplateObject`hello${1 + 1}world`;
// CHECK-NEXT: true false
checkTemplateObject`hellowo${6}rld`;
// CHECK-NEXT: true false
checkTemplateObject`hello\n${2}`;
// CHECK-NEXT: true false
checkTemplateObject`hello\n${2}`;
// CHECK-NEXT: true false
checkTemplateObject`hello\n${1}`;
// CHECK-NEXT: true false

// The same site returns the same template object every time.
for (var i = 0; i < 3; ++i) checkTemplateObject`hello${i}world`;
// CHECK-NEXT: true false
// CHECK-NEXT: true true
// CHECK-NEXT: true true
function site() {
  return checkTemplateObject`hello\n${2}`;
}
site();
site();
// CHECK-NEXT: true false
// CHECK-NEXT: true true

// IRGen emits loop tests and finally blocks more than once; every copy of a
// site still returns the site's template object.
function tag(t) {
  return t;
}
var seen = [];
var i = 0;
while (seen.push(tag`loop`) && i++ < 2);
print(seen[0] === seen[1], seen[1] === seen[2]);
// CHECK-NEXT: true true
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
// CHECK-NEXT: true true

// Direct + IR-fallback mixed-module consistency: plain functions and
// generators invoking identical tagged template literals must all use
// per-site identity and never collide across Direct and IR.
function a(x) {
  return id`x${x}y`;
}
function b(x) {
  return id`x${x}y`;
}
function* g(x) {
  yield id`x${x}y`;
}
function* g2(x) {
  yield id`x${x}y`;
}
print(
  a(1) === a(2),
  a(1) === b(1),
  g(1).next().value === g(2).next().value,
  g(1).next().value === g2(1).next().value,
  a(1) === g(1).next().value
);
// CHECK-NEXT: true false true false false

// Chained tagged templates share the same outer TaggedTemplateExpression start
// location; each template literal must key its site ID on its own opening
// backtick token, not the outer TaggedTemplateExpression start.
function t(s, ...v) {
  print(JSON.stringify(s), v.length);
  return t;
}
t`a${1}b${2}c``A``z${3}`;
// CHECK-NEXT: ["a","b","c"] 2
// CHECK-NEXT: ["A"] 0
// CHECK-NEXT: ["z",""] 1

// Chained tagged templates inside a generator (IR fallback under Direct).
function* gc() {
  yield t`a${1}b${2}c``A``z${3}`;
}
gc().next();
// CHECK-NEXT: ["a","b","c"] 2
// CHECK-NEXT: ["A"] 0
// CHECK-NEXT: ["z",""] 1
