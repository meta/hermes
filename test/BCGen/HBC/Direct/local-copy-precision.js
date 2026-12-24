/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Od -eager %s | %FileCheck --check-prefix=CHKOUT %s

// An already evaluated local operand is copied to a temporary only if a
// later operand can assign that same local.

// The subscripts assign only `c`, so the base `x` is used in place.
function subscriptInc(x) {
  var c = 0;
  return x[++c] + x[++c];
}
print("subscriptInc:", subscriptInc([10, 20, 30]));
// CHKOUT: subscriptInc: 50

// CHKBC-LABEL: Function<subscriptInc>(
// CHKBC-NOT: Mov
// CHKBC: Ret

// The right operand assigns only `b`, so `a` is used in place.
function binLater(a, b) {
  return a * (b = 2);
}
print("binLater:", binLater(7, 0));
// CHKOUT: binLater: 14

// CHKBC-LABEL: Function<binLater>(
// CHKBC-NOT: Mov
// CHKBC: Ret

// The last argument assigns only `b`, so neither the callee `f` nor the
// argument `a` is copied.
function callArgs(f, a, b) {
  return f(a, (b = 3));
}
print(
  "callArgs:",
  callArgs((x, y) => x * 10 + y, 4, 0),
);
// CHKOUT: callArgs: 43

// CHKBC-LABEL: Function<callArgs>(
// CHKBC-NOT: Mov
// CHKBC: Ret

// The cases below assign the operand itself and must still see its old value.

function compoundSelf(a) {
  return a + (a += 5);
}
print("compoundSelf:", compoundSelf(1));
// CHKOUT: compoundSelf: 7

function logicalSelf(a) {
  return a + (a ||= 9);
}
print("logicalSelf:", logicalSelf(0));
// CHKOUT: logicalSelf: 9

function updateSelf(a) {
  return a + a++ + a;
}
print("updateSelf:", updateSelf(1));
// CHKOUT: updateSelf: 4

function destructuringSelf(a) {
  var b = 1;
  return a + (([a, b] = [10, 20]), a + b);
}
print("destructuringSelf:", destructuringSelf(1));
// CHKOUT: destructuringSelf: 31

function baseAssignedInKey(o, p) {
  return o[((o = p), "k")];
}
print("baseAssignedInKey:", baseAssignedInKey({k: 1}, {k: 2}));
// CHKOUT: baseAssignedInKey: 1

function calleeAssignedInArg(f, g) {
  return f(((f = g), 1));
}
print(
  "calleeAssignedInArg:",
  calleeAssignedInArg(x => x + 100, x => x + 200),
);
// CHKOUT: calleeAssignedInArg: 101

function argAssignedLater(f, a) {
  return f(a, (a = 5));
}
print("argAssignedLater:", argAssignedLater((x, y) => x * 10 + y, 1));
// CHKOUT: argAssignedLater: 15

function memberStoreAssignsKey(x, i) {
  x[i] = (i = 2);
  return x.join(",") + "/" + i;
}
print("memberStoreAssignsKey:", memberStoreAssignsKey([0, 0, 0], 0));
// CHKOUT: memberStoreAssignsKey: 2,0,0/2

function memberCallReceiverAssigned(o, p) {
  return o.f(((o = p), 0));
}
print(
  "memberCallReceiverAssigned:",
  memberCallReceiverAssigned(
    {
      f() {
        return this.n;
      },
      n: 1,
    },
    {n: 2},
  ),
);
// CHKOUT: memberCallReceiverAssigned: 1

function tagReceiverAssigned(o, p) {
  return o.tag`${((o = p), 0)}`;
}
print(
  "tagReceiverAssigned:",
  tagReceiverAssigned(
    {
      tag() {
        return this.n;
      },
      n: 1,
    },
    {n: 2},
  ),
);
// CHKOUT: tagReceiverAssigned: 1

// A nested function's own `a` is a different binding.
function nestedShadow(a) {
  return (
    a +
    (() => {
      var a = 3;
      a = 4;
      return a;
    })()
  );
}
print("nestedShadow:", nestedShadow(1));
// CHKOUT: nestedShadow: 5

// The key assignment is nested inside another member store.
function nestedMemberStore(a, x) {
  return a + ((x[(a = 3)] = 1), a);
}
print("nestedMemberStore:", nestedMemberStore(1, []));
// CHKOUT: nestedMemberStore: 4

// The later operand assigns more locals than the analysis tracks one by one,
// and `a` comes after the rest, so it must still count as assigned.
function manyAssignedLater(a) {
  var b, c, d, e, f, g, h, i, j;
  return a + ((b = c = d = e = f = g = h = i = j = 0), (a = 100), 0);
}
print("manyAssignedLater:", manyAssignedLater(1));
// CHKOUT: manyAssignedLater: 1
