/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Promises that end up following each other stay pending instead of hanging
// or settling.

function watch(name, p) {
  p.then(
    function (v) { print(name, 'fulfilled', v); },
    function (e) { print(name, 'rejected', e.constructor.name); },
  );
}

print('start');
// CHECK: start

var resA;
var a = new Promise(function (r) { resA = r; });
var b = new Promise(function (r) { r(a); });
watch('b', b);
resA(b);
watch('a', a);
print('direct cycle');
// CHECK-NEXT: direct cycle

var q;
var p = Promise.resolve({ then: function (r) { r(q); } });
q = new Promise(function (r) { r(p); });
watch('q', q);

var resC;
var c = new Promise(function (r) { resC = r; });
var d = new Promise(function (r) { r(c); });
var e = new Promise(function (r) { r(d); });
resC(e);
watch('e', e);

// Controls: an acyclic chain settles, and resolving with itself rejects.
var resRoot;
var chain = new Promise(function (r) { resRoot = r; });
for (var i = 0; i < 1000; ++i) {
  chain = (function (prev) {
    return new Promise(function (r) { r(prev); });
  })(chain);
}
watch('chain', chain);
resRoot(42);

var resSelf;
var self = new Promise(function (r) { resSelf = r; });
resSelf(self);
watch('self', self);

// Adopting the head of a chain built end-first repoints its links; the chain
// still settles, and a cycle closed through a repointed link is caught.
function chain3() {
  var c = {rs: [], ps: []};
  for (var i = 0; i < 3; ++i) {
    c.ps.push(new Promise(function (r) { c.rs.push(r); }));
  }
  c.rs[0](c.ps[1]);
  c.rs[1](c.ps[2]);
  return c;
}
var c1 = chain3();
var x = new Promise(function (r) { r(c1.ps[0]); });
watch('ps0', c1.ps[0]);
watch('ps1', c1.ps[1]);
watch('x', x);
c1.rs[2](7);

var c2 = chain3();
var z = new Promise(function (r) { r(c2.ps[0]); });
watch('z', z);
c2.rs[2](c2.ps[0]);

// Adopting through frozen promises still settles.
var frozenOne = new Promise(function (r) { r(Promise.resolve(1)); });
Object.freeze(frozenOne);
watch('frozen one', new Promise(function (r) { r(frozenOne); }));

var resEnd;
var end = new Promise(function (r) { resEnd = r; });
var mid = new Promise(function (r) { r(end); });
var resEnd2;
var end2 = new Promise(function (r) { resEnd2 = r; });
resEnd(end2);
Object.freeze(mid);
watch('frozen two', new Promise(function (r) { r(mid); }));
resEnd2(2);

setTimeout(function () { print('done'); }, 0);
// CHECK-NEXT: chain fulfilled 42
// CHECK-NEXT: self rejected TypeError
// CHECK-NEXT: ps0 fulfilled 7
// CHECK-NEXT: ps1 fulfilled 7
// CHECK-NEXT: x fulfilled 7
// CHECK-NEXT: frozen one fulfilled 1
// CHECK-NEXT: frozen two fulfilled 2
// CHECK-NEXT: done
