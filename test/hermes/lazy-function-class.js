/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s

// The prototype of each kind of created function, and materialization of the
// lazily created functions.

function f() {}
var arrow = () => 1;
class Base {}
print(Object.getPrototypeOf(f) === Function.prototype);
print(Object.getPrototypeOf(arrow) === Function.prototype);
print(Object.getPrototypeOf(Base) === Function.prototype);
// CHECK: true
// CHECK-NEXT: true
// CHECK-NEXT: true

function* g1() {}
function* g2() {}
var gp = Object.getPrototypeOf(g1);
print(gp === Object.getPrototypeOf(g2));
print(gp !== Function.prototype);
print(Object.getPrototypeOf(gp) === Function.prototype);
// CHECK-NEXT: true
// CHECK-NEXT: true
// CHECK-NEXT: true

async function a1() {}
async function a2() {}
var ap = Object.getPrototypeOf(a1);
print(ap === Object.getPrototypeOf(a2));
print(ap !== Function.prototype);
print(Object.getPrototypeOf(ap) === Function.prototype);
print(gp !== ap);
// CHECK-NEXT: true
// CHECK-NEXT: true
// CHECK-NEXT: true
// CHECK-NEXT: true

class A {}
class B extends A {}
print(Object.getPrototypeOf(B) === A);
// CHECK-NEXT: true

// A prototype change before any property access.
var X = {};
function h() {}
Object.setPrototypeOf(h, X);
print(Object.getPrototypeOf(h) === X);
print(h.name, h.length, typeof h.prototype);
// CHECK-NEXT: true
// CHECK-NEXT: h 0 object
print(Object.getPrototypeOf(h) === X);
// CHECK-NEXT: true

var after = function () {};
print(Object.getPrototypeOf(after) === Function.prototype);
// CHECK-NEXT: true

// Materialization after creation.
function m(a, b) {}
print(m.name, m.length, typeof m.prototype);
// CHECK-NEXT: m 2 object
var arrow2 = (a) => a;
print(arrow2.name, arrow2.length, arrow2.hasOwnProperty('prototype'));
// CHECK-NEXT: arrow2 1 false
async function am(a) {}
print(am.name, am.length, am.hasOwnProperty('prototype'));
// CHECK-NEXT: am 1 false
function* gm() {}
print(gm.name, gm.length, gm.hasOwnProperty('prototype'));
// CHECK-NEXT: gm 0 true
