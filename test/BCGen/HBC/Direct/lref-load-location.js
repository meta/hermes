/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s
// RUN: %hermes -Od %s | %FileCheck %s

// Verify stack-trace column parity between IR and DirectBCGen when a member
// read throws inside ++/--/+=/??=, or a global read throws inside a typeof
// comparison.

function frameCol(fn, frameIdx) {
  try {
    fn();
  } catch (e) {
    var line = e.stack.split("\n")[frameIdx];
    return line.replace(/.*:(\d+)\)$/, "$1");
  }
  return "no-throw";
}

var a = {};
var u = undefined;

function postInc() { a.b.c++; }
function preInc() { ++u.b; }
function postDecIdx() { u[0]--; }
function addAssign() { u.b += 1; }
function nullishAssign() { u.b ??= 1; }

print("postInc:", frameCol(postInc, 1));
// CHECK: postInc: 25
print("preInc:", frameCol(preInc, 1));
// CHECK-NEXT: preInc: 24
print("postDecIdx:", frameCol(postDecIdx, 1));
// CHECK-NEXT: postDecIdx: 26
print("addAssign:", frameCol(addAssign, 1));
// CHECK-NEXT: addAssign: 25
print("nullishAssign:", frameCol(nullishAssign, 1));
// CHECK-NEXT: nullishAssign: 29

class Priv {
  #x = 1;
  get #g() { throw new Error("priv-get"); }
  set #g(v) {}
  static incField(o) { o.#x++; }
  static addAcc(o) { o.#g += 1; }
}
print("privField:", frameCol(function () { Priv.incField({}); }, 1));
// CHECK-NEXT: privField: 25
print("privAcc:", frameCol(function () { Priv.addAcc(new Priv()); }, 2));
// CHECK-NEXT: privAcc: 23

class Base {
  get p() { throw new Error("super-get"); }
  set p(v) {}
}
class Sub extends Base {
  incById() { super.p++; }
  addByVal() { super["p"] += 1; }
}
var sub = new Sub();
print("superById:", frameCol(function () { sub.incById(); }, 2));
// CHECK-NEXT: superById: 20
print("superByVal:", frameCol(function () { sub.addByVal(); }, 2));
// CHECK-NEXT: superByVal: 21

Object.defineProperty(globalThis, "badGlobal", {
  get() { throw new Error("global-get"); },
});
function typeofCond() { if ("string" === typeof badGlobal) return 1; }
print("typeofCond:", frameCol(typeofCond, 2));
// CHECK-NEXT: typeofCond: 42
