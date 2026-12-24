/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --check-prefix=CHKOUT %s

// A compound assignment to a local held in a register writes the result
// straight into that register.

function compoundOnly(s, x) {
  s += x;
  s ^= x;
  return s;
}
print("compoundOnly:", compoundOnly(5, 3));
// CHKOUT: compoundOnly: 11

// CHKBC-LABEL: Function<compoundOnly>(
// CHKBC: LoadParam [[S:r[0-9]+]], 1
// CHKBC-NEXT: LoadParam [[X:r[0-9]+]], 2
// CHKBC-NEXT: Add [[S]], [[S]], [[X]]
// CHKBC-NEXT: BitXor [[S]], [[S]], [[X]]
// CHKBC-NEXT: Ret [[S]]

function selfAssignInRhs(s) {
  s += (s = 5);
  return s;
}
print("selfAssignInRhs:", selfAssignInRhs(1));
// CHKOUT: selfAssignInRhs: 6

function selfUpdateInRhs(s) {
  s += s++;
  return s;
}
print("selfUpdateInRhs:", selfUpdateInRhs(1));
// CHKOUT: selfUpdateInRhs: 2

function valueOfCompound(s) {
  var y = (s += 2);
  return y + "/" + s;
}
print("valueOfCompound:", valueOfCompound(1));
// CHKOUT: valueOfCompound: 3/3

// The compound result is the local's own register, so a later operand that
// assigns the local must not change the value already taken.
function compoundThenAssign(s) {
  return (s += 2) + (s = 10);
}
print("compoundThenAssign:", compoundThenAssign(1));
// CHKOUT: compoundThenAssign: 13

function pair(a, b) {
  return a + "," + b;
}
function compoundArgThenAssign(s) {
  return pair((s += 2), (s = 10));
}
print("compoundArgThenAssign:", compoundArgThenAssign(1));
// CHKOUT: compoundArgThenAssign: 3,10

function stringConcat(s) {
  s += "b";
  s += 1;
  return s;
}
print("stringConcat:", stringConcat("a"));
// CHKOUT: stringConcat: ab1

// A throwing operator leaves the local unchanged.
function throwKeepsOld() {
  var s = 1n;
  try {
    s += 1;
  } catch (e) {
    return e.name + "/" + s;
  }
  return "no throw";
}
print("throwKeepsOld:", throwKeepsOld());
// CHKOUT: throwKeepsOld: TypeError/1

// Inside a loop the old value is the previous iteration's result.
function loopSum(a) {
  var s = 0;
  for (var i = 0; i < a.length; i++) s += a[i];
  return s;
}
print("loopSum:", loopSum([1, 2, 3, 4]));
// CHKOUT: loopSum: 10

function letCompound(n) {
  let s = 1;
  for (let i = 0; i < n; i++) s *= 2;
  return s;
}
print("letCompound:", letCompound(5));
// CHKOUT: letCompound: 32

// Inside the loop `s` may be uninitialized, so the runtime check throws.
function tdzCompound() {
  var r = "no throw";
  for (var k = 0; k < 2; k++) {
    try {
      if (k === 1) s += 1;
    } catch (e) {
      r = e.name;
    }
  }
  let s = 0;
  return r;
}
print("tdzCompound:", tdzCompound());
// CHKOUT: tdzCompound: ReferenceError
