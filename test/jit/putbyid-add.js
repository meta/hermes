/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xhermes-internal-test-methods %s > %t.int
// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xhermes-internal-test-methods %s > %t.jit && diff %t.int %t.jit
// RUN: %FileCheck --match-full-lines %s < %t.jit
// REQUIRES: jit
// UNSUPPORTED: handle_san

// A PutById that adds a property. A compiled site that has cached an add
// calls the function's add thunk (pinned in putbyid-add-emitted.js), which
// does what _jit_put_by_id() does on an add cache hit when the object is
// young and the slot has room, and declines everything else to the helper.
// Each case below runs often enough to be compiled after the caches are
// warm, and the interpreter's output is the reference.

function show(name, v) {
  print(name, JSON.stringify(v));
}

// Direct slots, then the property storage, then past its first capacity,
// with a value of every kind.
var sym = Symbol('s');
var shared = {shared: true};
function Wide(i) {
  this.a = i;
  this.b = i + 0.5;
  this.c = 'str' + i;
  this.d = null;
  this.e = undefined;
  this.f = true;
  this.g = shared;
  this.h = sym;
  this.i = 1e300 / (i + 1);
  this.j = -0;
  this.k = [i];
  this.l = i * 3;
  this.m = 0.1 * i;
  this.n = i & 1 ? 'odd' : 0;
  this.o = {i: i};
  this.p = i - 1;
  this.q = i + 1;
  this.r = NaN;
}
function checkWide() {
  var bad = 0;
  for (var i = 0; i < 3000; ++i) {
    var w = new Wide(i);
    if (
      w.a !== i ||
      w.b !== i + 0.5 ||
      w.c !== 'str' + i ||
      w.d !== null ||
      w.e !== undefined ||
      w.f !== true ||
      w.g !== shared ||
      w.h !== sym ||
      w.i !== 1e300 / (i + 1) ||
      !Object.is(w.j, -0) ||
      w.k[0] !== i ||
      w.l !== i * 3 ||
      w.m !== 0.1 * i ||
      w.n !== (i & 1 ? 'odd' : 0) ||
      w.o.i !== i ||
      w.p !== i - 1 ||
      w.q !== i + 1 ||
      w.r === w.r ||
      Object.keys(w).join('') !== 'abcdefghijklmnopqr'
    )
      ++bad;
  }
  return bad;
}
print('wide bad', checkWide());
// CHECK:wide bad 0

// The same site adds to objects of one class and stores to objects that
// already have the property.
function setP(o, v) {
  o.p = v;
}
function mixed() {
  var out = [];
  for (var i = 0; i < 40; ++i) {
    var fresh = {a: i};
    setP(fresh, i);
    var has = {a: i, p: -1};
    setP(has, i + 100);
    out.push(fresh.p, has.p, Object.keys(fresh).length);
  }
  return out;
}
show('mixed', mixed().slice(-6));
// CHECK-NEXT:mixed [38,138,2,39,139,2]

// An accessor that appears on the prototype after the add was cached must
// be called, and a read-only property there must stop the add.
function Proto() {}
function addQ(o, v) {
  o.q = v;
}
function addQStrict(o, v) {
  'use strict';
  o.q = v;
}
var log = [];
for (var i = 0; i < 20; ++i) {
  var o = new Proto();
  addQ(o, i);
  addQStrict(o, i);
  if (!o.hasOwnProperty('q') || o.q !== i) log.push('bad warm ' + i);
}
Object.defineProperty(Proto.prototype, 'q', {
  set: function (v) {
    log.push('setter ' + v);
  },
  get: function () {
    return 'from getter';
  },
  configurable: true,
});
for (var i = 0; i < 3; ++i) {
  var o = new Proto();
  addQ(o, i);
  log.push(o.hasOwnProperty('q'), o.q);
}
Object.defineProperty(Proto.prototype, 'q', {
  value: 'read-only',
  writable: false,
  configurable: true,
});
for (var i = 0; i < 3; ++i) {
  var o = new Proto();
  addQ(o, i);
  log.push(o.hasOwnProperty('q'), o.q);
  try {
    addQStrict(o, i);
    log.push('no throw');
  } catch (e) {
    log.push(e.name);
  }
}
delete Proto.prototype.q;
for (var i = 0; i < 3; ++i) {
  var o = new Proto();
  addQ(o, i);
  log.push(o.hasOwnProperty('q'), o.q);
}
show('proto', log);
// CHECK-NEXT:proto ["setter 0",false,"from getter","setter 1",false,"from getter","setter 2",false,"from getter",false,"read-only","TypeError",false,"read-only","TypeError",false,"read-only","TypeError",true,0,true,1,true,2]

// The same shape under another prototype is another class, and an object
// that cannot be extended takes no property.
function addR(o, v) {
  o.r = v;
}
function addRStrict(o, v) {
  'use strict';
  o.r = v;
}
var log2 = [];
for (var i = 0; i < 20; ++i) {
  var o = {x: i};
  addR(o, i);
  if (o.r !== i) log2.push('bad warm ' + i);
}
var otherProto = {
  set r(v) {
    log2.push('other setter ' + v);
  },
};
for (var i = 0; i < 3; ++i) {
  var o = {x: i};
  Object.setPrototypeOf(o, otherProto);
  addR(o, i);
  log2.push(o.hasOwnProperty('r'));
}
for (var i = 0; i < 3; ++i) {
  var o = Object.preventExtensions({x: i});
  addR(o, i);
  log2.push('r' in o);
  try {
    addRStrict(o, i);
    log2.push('no throw');
  } catch (e) {
    log2.push(e.name);
  }
  var fr = Object.freeze({x: i});
  addR(fr, i);
  log2.push('r' in fr);
}
show('other', log2);
// CHECK-NEXT:other ["other setter 0",false,"other setter 1",false,"other setter 2",false,false,"TypeError",false,false,"TypeError",false,false,"TypeError",false]

// Objects that were promoted before the add: the thunk declines an old
// object, and the helper adds the property with its barriers.
function addS(o, v) {
  o.s = v;
}
var olds = [];
for (var i = 0; i < 2000; ++i) olds.push({id: i});
for (var i = 0; i < 20; ++i) addS({id: -1}, {v: i});
gc();
gc();
for (var i = 0; i < olds.length; ++i) addS(olds[i], {v: i});
gc();
var badOld = 0;
for (var i = 0; i < olds.length; ++i)
  if (olds[i].s.v !== i || olds[i].id !== i) ++badOld;
print('old bad', badOld);
// CHECK-NEXT:old bad 0

// Adds while the old generation fills and is collected: the result classes
// are reached through weak references, and every object must come out with
// its own values.
function Node(i, prev) {
  this.id = i;
  this.prev = prev;
  this.w = i * 0.25;
  this.tag = 't' + (i & 7);
  this.extra1 = i;
  this.extra2 = prev;
  this.extra3 = null;
  this.extra4 = i + 0.125;
}
function churn() {
  var keep = [];
  var bad = 0;
  var prev = null;
  for (var i = 0; i < 60000; ++i) {
    var n = new Node(i, prev);
    if ((i & 63) === 0) keep.push(n);
    prev = i & 1023 ? n : null;
    if (
      n.id !== i ||
      n.w !== i * 0.25 ||
      n.tag !== 't' + (i & 7) ||
      n.extra1 !== i ||
      n.extra3 !== null ||
      n.extra4 !== i + 0.125
    )
      ++bad;
  }
  for (var k = 0; k < keep.length; ++k) {
    var n = keep[k];
    if (n.id !== k * 64 || n.extra1 !== n.id || n.extra4 !== n.id + 0.125)
      ++bad;
  }
  return bad;
}
print('churn bad', churn());
// CHECK-NEXT:churn bad 0

// A dictionary-mode object, and a property added after a delete.
function addT(o, v) {
  o.t = v;
}
var log3 = [];
for (var i = 0; i < 30; ++i) {
  var d = {a: 1, b: 2, c: 3};
  delete d.b;
  addT(d, i);
  var big = {};
  for (var k = 0; k < 70; ++k) big['k' + k] = k;
  addT(big, i);
  if (d.t !== i || big.t !== i || Object.keys(d).join('') !== 'act')
    log3.push('bad ' + i);
}
show('dict', log3);
// CHECK-NEXT:dict []
