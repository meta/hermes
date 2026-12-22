/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc=false -O0 %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 %s | %FileCheck --check-prefix=CHKOUT %s
// RUN: %hermes -Xdirect-hbc -O0 -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s

// Plain computed store must not emit upfront JmpTypeOfIs / ToPropertyKey.
function setElem(a, i, v) {
  a[i] = v;
}
// CHKBC-LABEL: Function<setElem>(4 params,
// CHKBC-NOT: JmpTypeOfIs
// CHKBC-NOT: ToPropertyKey
// CHKBC: PutByVal
// CHKBC: Ret

var log = [];
function L(x) {
  log.push(x);
  return x;
}
var o2 = {
  toString() {
    L("ts");
    return "k";
  },
};

// 1. Plain assignment evaluates RHS before ToPropertyKey(key).
var t = {};
log = [];
t[o2] = L("rhs");
print("plain:", log.join(","), t.k);
// CHKOUT: plain: rhs,ts rhs

// 2. Plain assignment to undefined evaluates RHS before throwing TypeError.
var u = undefined;
log = [];
try {
  u[o2] = L("r");
} catch (e) {
  log.push(e.name);
}
print("undef:", log.join(","));
// CHKOUT-NEXT: undef: r,ts,TypeError

// 3. Mutable local key is still protected against mutation in RHS.
function testLocalMutKey() {
  var a = [0, 0];
  var k = 0;
  a[k] = (k = 1, 42);
  var r1 = a[0] + "," + a[1] + "," + k;
  var b = [10, 20];
  var j = 0;
  b[j] += (j = 1, 5);
  var r2 = b[0] + "," + b[1] + "," + j;
  var c = [0, 0];
  var i = 0;
  i = (c[i] = 7);
  var r3 = c[0] + "," + c[1] + "," + i;
  return r1 + "|" + r2 + "|" + r3;
}
print("mutKey:", testLocalMutKey());
// CHKOUT-NEXT: mutKey: 42,0,1|15,20,1|7,0,7

// 4. Compound, logical, update, and destructuring assignments match IR/Node.
t = { k: 10 };
log = [];
t[o2] += L("rhs2");
print("compound:", log.join(","), t.k);
// CHKOUT-NEXT: compound: ts,rhs2,ts 10rhs2

t = {};
log = [];
t[o2] ??= L("rhs3");
print("nullish:", log.join(","), t.k);
// CHKOUT-NEXT: nullish: ts,rhs3,ts rhs3

t = { k: 1 };
log = [];
t[o2]++;
print("update:", log.join(","), t.k);
// CHKOUT-NEXT: update: ts,ts 2

t = {};
log = [];
({ a: t[o2] } = {
  get a() {
    return L("destr");
  },
});
print("destr:", log.join(","), t.k);
// CHKOUT-NEXT: destr: destr,ts destr
