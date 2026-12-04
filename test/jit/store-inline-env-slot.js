/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// StoreToEnvironment, StoreNPToEnvironment and PutOwnBySlotIdx store into
// young targets and into old ones. The stores that need no write barrier
// are emitted inline and the rest go through the store thunk or a helper
// (pinned in store-env-slot-inline-emitted.js).
// An old target that receives a young pointer needs its card dirtied: with
// HERMES_SLOW_DEBUG, HadesGC::verifyCardTable() checks that at the next
// young collection, and the read-back after it sees a freed cell otherwise.

function makeCounter() {
  var num = 0; // StoreNPToEnvironment
  var obj = null; // StoreToEnvironment
  var any = undefined;
  return {
    setNum: function (v) {
      num = v + 1;
    },
    setObj: function (v) {
      obj = {v: v};
    },
    setAny: function (v) {
      any = v;
    },
    get: function () {
      return [num, obj && obj.v, any];
    },
  };
}

function literal(a, b, c, d, e, f, g, h) {
  // PutOwnBySlotIdx, direct slots and out-of-line ones.
  return {p0: a, p1: b, p2: c, p3: d, p4: e, p5: f, p6: g, p7: h};
}

function alloc(i) {
  return {a: i};
}
function churn(n) {
  var s = 0;
  for (var i = 0; i < n; ++i)
    s += alloc(i).a;
  return s;
}

function show(x) {
  return typeof x === 'object' && x !== null ? JSON.stringify(x) : String(x);
}

var c = makeCounter();
// Young environment.
c.setNum(1);
c.setObj(2);
c.setAny('s');
print(c.get().map(show).join(' '));
// CHECK:2 2 s

// Old environment: two full collections promote it.
gc();
gc();
var vals = [3.5, 'str', {k: 1}, [1, 2], true, null, undefined, 1e300, -0];
for (var i = 0; i < vals.length; ++i) {
  c.setNum(i + 0.25);
  c.setObj(i);
  c.setAny(vals[i]);
  // The stored objects are young; a young collection must find them through
  // the old environment's card.
  churn(300000);
  print(c.get().map(show).join(' '));
}
// CHECK-NEXT:1.25 0 3.5
// CHECK-NEXT:2.25 1 str
// CHECK-NEXT:3.25 2 {"k":1}
// CHECK-NEXT:4.25 3 [1,2]
// CHECK-NEXT:5.25 4 true
// CHECK-NEXT:6.25 5 null
// CHECK-NEXT:7.25 6 undefined
// CHECK-NEXT:8.25 7 1e+300
// CHECK-NEXT:9.25 8 0

var lits = [];
for (var i = 0; i < 4; ++i)
  lits.push(literal(i, i + 0.5, 's' + i, {i: i}, [i], null, i * 1.25, -i));
churn(300000);
gc();
for (var i = 0; i < 4; ++i)
  print(show(lits[i]));
// CHECK-NEXT:{"p0":0,"p1":0.5,"p2":"s0","p3":{"i":0},"p4":[0],"p5":null,"p6":0,"p7":0}
// CHECK-NEXT:{"p0":1,"p1":1.5,"p2":"s1","p3":{"i":1},"p4":[1],"p5":null,"p6":1.25,"p7":-1}
// CHECK-NEXT:{"p0":2,"p1":2.5,"p2":"s2","p3":{"i":2},"p4":[2],"p5":null,"p6":2.5,"p7":-2}
// CHECK-NEXT:{"p0":3,"p1":3.5,"p2":"s3","p3":{"i":3},"p4":[3],"p5":null,"p6":3.75,"p7":-3}
