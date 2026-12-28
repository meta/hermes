/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Werror -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Werror -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -Werror -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s

// What untyped code can do with a typed class expression and its instances.

'use strict';

const L: any = class {
  x: any = 1;
  getX(): any { return this.x; }
  callGetX(): any { return this.getX(); }
  set(x: any): void { this.x = x; }
};
const o: any = new L();

function attempt(f: any): void {
  try {
    print(f());
  } catch (e) {
    print(e.name + ': ' + e.message);
  }
}

// An instance is an ordinary object to read from.
print(o.x, o.getX(), 'x' in o, Object.keys(o).join(), JSON.stringify(o));
// CHECK: 1 1 true x {"x":1}
print(String(o), o.hasOwnProperty('x'), o.hasOwnProperty('getX'));
// CHECK-NEXT: [object Object] true false
print(o instanceof L, Object.getPrototypeOf(o) === L.prototype);
// CHECK-NEXT: true true

// Typed objects are frozen to untyped code. The code of the class is typed.
attempt(() => { o.x = 2; });
// CHECK-NEXT: TypeError: Cannot assign to read-only property 'x'
attempt(() => { o.z = 2; });
// CHECK-NEXT: TypeError: Cannot add new property 'z'
attempt(() => delete o.x);
// CHECK-NEXT: TypeError: Property is not configurable
attempt(() => { L.prototype.getX = null; });
// CHECK-NEXT: TypeError: Cannot assign to read-only property 'getX'
attempt(() => { L.prototype.z = null; });
// CHECK-NEXT: TypeError: Cannot add new property 'z'
o.set(3);
print(o.x, o.callGetX());
// CHECK-NEXT: 3 3

attempt(() => L());
// CHECK-NEXT: TypeError: Class constructor invoked without new
L.s = 5;
print(L.s);
// CHECK-NEXT: 5

// The class looks like an untyped one.
print(o.constructor === L, String(L));
// CHECK-NEXT: true function L() { [bytecode] }
class A {}
const E: any = class extends A {
  nested: any = class {};
};
print(Object.getPrototypeOf(E) === A, new E().nested.name);
// CHECK-NEXT: true nested
const m: any = L.prototype.getX;
attempt(() => new m());
// CHECK-NEXT: TypeError: Function is not a constructor

const Bound: any = L.bind(null);
print(new Bound().callGetX());
// CHECK-NEXT: 1

// An instance can have another prototype than the class's. Typed code still
// finds the methods of the class.
class Base {
  a(): any { return 'a'; }
  b(): any { return this.a(); }
}
const M: any = class extends Base {
  a(): any { return 'A' + super.a(); }
  c(): any { return this.b() + this.a(); }
};
const untyped: any = new Function(
  'L',
  'M',
  'attempt',
  `
  class U extends L {
    z() { return 1; }
    getX() { return 'U' + super.getX(); }
  }
  const u = new U();
  print(u.z(), u.getX(), u.callGetX(), u instanceof U, u instanceof L);
  print(Object.keys(u).join());
  // The instances of an untyped class share one internal prototype.
  const parent = Object.getPrototypeOf(u);
  print(parent === U.prototype, Object.getPrototypeOf(parent) === U.prototype);
  print(Object.getPrototypeOf(new U()) === parent);
  class V extends L { getX() { return 'V'; } }
  const v = new V();
  print(new U().getX(), new V().getX(), v.callGetX(), new L().getX());
  class W extends M { d() { return this.c(); } }
  print(new W().c(), new W().d(), new W().b());
  attempt(() => new (class extends L { y = 1; })());
  attempt(() => new (class extends L { constructor() { super(); this.x = 2; } })());

  function F() {}
  F.prototype = {hi: 5};
  const f = Reflect.construct(L, [], F);
  print(f.x, f.hi, f.getX, L.prototype.callGetX.call(f));
  print(F.prototype.isPrototypeOf(f), f instanceof L);
  F.prototype = 1;
  print(Reflect.construct(L, [], F).toString());
  print(new (new Proxy(L, {}))().callGetX());
  `,
);
untyped(L, M, attempt);
// CHECK-NEXT: 1 U1 1 true true
// CHECK-NEXT: x
// CHECK-NEXT: false true
// CHECK-NEXT: true
// CHECK-NEXT: U1 V 1 1
// CHECK-NEXT: AaAa AaAa Aa
// CHECK-NEXT: TypeError: Cannot add new property 'y'
// CHECK-NEXT: TypeError: Cannot assign to read-only property 'x'
// CHECK-NEXT: 1 5 undefined 1
// CHECK-NEXT: true false
// CHECK-NEXT: [object Object]
// CHECK-NEXT: 1

// The getter of new.target.prototype can evaluate the class expression again.
function* classes(): any {
  while (true) {
    yield class {
      m(): void {}
      method(): any { return this.m; }
    };
  }
}
const reentrant: any = new Function(
  'it',
  `
  const A = it.next().value;
  const proto = {};
  let B;
  let reads = 0;
  const target = new Proxy(function () {}, {
    get(t, key) {
      if (key !== 'prototype') return t[key];
      if (++reads === 1) B = it.next().value;
      return proto;
    },
  });
  Reflect.construct(A, [], target);
  const o = Reflect.construct(B, [], target);
  print(B.prototype.method.call(o) === B.prototype.m, proto.isPrototypeOf(o));
  // The same prototype with the next evaluation of the class.
  const C = it.next().value;
  const p = Reflect.construct(C, [], target);
  print(C.prototype.method.call(p) === C.prototype.m, proto.isPrototypeOf(p));
  // One for each instance: no 'this' is allocated before the class is called.
  print(reads);
  `,
);
reentrant(classes());
// CHECK-NEXT: true true
// CHECK-NEXT: true true
// CHECK-NEXT: 3

attempt(() => { L.prototype = {}; });
// CHECK-NEXT: TypeError: Cannot assign to read-only property 'prototype'
