/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=off %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// RUN: %hermes -lazy -fno-inline -Xjit=force -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNTLAZY %s
// REQUIRES: jit

// HermesBuiltin.applyArguments from JIT code (_jit_forward_arguments): the
// implicit constructor of a derived class, which forwards new.target too.
//
// Forwards: B 6 + 1, C 1, D 3, E 1, F 1, G 2 (G to B, B to A), MyError 1,
// MyArray 1, callsClass 1: 18. Under -lazy the optimizer does not lower
// callsClass's apply, so 17; the implicit constructors forward in IRGen and
// are lowered either way, and their bases are lazy when first forwarded to.

// Every `new` of a derived class below runs its implicit constructor, which
// forwards its arguments and new.target to the base.

class A {
  constructor(a, b) {
    this.nt = new.target.name;
    this.n = arguments.length;
    this.a = a;
    this.b = b;
  }
}
class B extends A {}

function RetObj(a, b) {
  return {kind: 'obj', nt: new.target.name, n: arguments.length, b: b};
}
class C extends RetObj {}

// Returns a primitive after a collection: the result is the receiver, which
// has moved. lastThis keeps the receiver for the identity check.
var lastThis;
function RetPrim(a) {
  this.a = a;
  this.nt = new.target.name;
  lastThis = this;
  gc();
  return 42;
}
class D extends RetPrim {}

function Plain(x, y) {
  this.x = x;
  this.y = y;
  this.nt = new.target.name;
}
var BoundBase = Plain.bind(null, 'bound');
BoundBase.prototype = Plain.prototype;
class E extends BoundBase {}

var ProxyBase = new Proxy(A, {
  construct: function (target, args, newTarget) {
    return {kind: 'trap', n: args.length, nt: newTarget.name};
  },
});
class F extends ProxyBase {}

// Three levels: G's implicit constructor forwards to B's, which forwards to
// A's.
class G extends B {}

// Native constructors as bases: the receiver passed is undefined and the
// base makes the object.
class MyError extends Error {}
class MyArray extends Array {}

function callsClass() {
  return A.apply(this, arguments);
}

print('construct');
for (var i = 0; i < 6; ++i) {
  var b = new B(i, 'x');
  print(b.nt, b.n, b.a, b.b, b instanceof B, b instanceof A);
}
var b0 = new B();
print(b0.nt, b0.n, b0.a);
var c = new C(1, 2, 3);
print(c.kind, c.nt, c.n, c.b, c instanceof C);
for (var i = 0; i < 3; ++i) {
  var d = new D(i);
  // Reuse the memory the receiver was in before it moved.
  var junk = [];
  for (var j = 0; j < 200; ++j) junk.push({a: 'junk', nt: 'junk'});
  d.extra = i + 100;
  print(
    d === lastThis,
    d.a,
    d.nt,
    d.extra,
    d instanceof D,
    Object.keys(d).join(),
  );
}
var e = new E('arg');
print(e.x, e.y, e.nt, e instanceof E, e instanceof Plain);
var f = new F(1, 2, 3, 4);
print(f.kind, f.n, f.nt);
var g = new G(8, 9);
print(g.nt, g.n, g.a, g.b, g instanceof G);
var me = new MyError('msg');
print(me instanceof MyError, me instanceof Error, me.message);
var ma = new MyArray(3);
print(ma instanceof MyArray, Array.isArray(ma), ma.length);
try {
  callsClass(1);
} catch (err) {
  print(err.name, err.message);
}

// CHECK: construct
// CHECK-NEXT: B 2 0 x true true
// CHECK-NEXT: B 2 1 x true true
// CHECK-NEXT: B 2 2 x true true
// CHECK-NEXT: B 2 3 x true true
// CHECK-NEXT: B 2 4 x true true
// CHECK-NEXT: B 2 5 x true true
// CHECK-NEXT: B 0 undefined
// CHECK-NEXT: obj C 3 2 false
// CHECK-NEXT: true 0 D 100 true a,nt,extra
// CHECK-NEXT: true 1 D 101 true a,nt,extra
// CHECK-NEXT: true 2 D 102 true a,nt,extra
// CHECK-NEXT: bound arg E true true
// CHECK-NEXT: trap 4 F
// CHECK-NEXT: G 2 8 9 true
// CHECK-NEXT: true true msg
// CHECK-NEXT: true true 3
// CHECK-NEXT: TypeError Class constructor invoked without new

// CNT: NumForwardedCalls: 18{{$}}
// CNTLAZY: NumForwardedCalls: 17{{$}}
