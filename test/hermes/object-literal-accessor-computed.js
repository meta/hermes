/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// Object literal properties are defined left to right, so a computed key or
// a spread between two accessors with the same name takes effect in order.

function show(o) {
  var d = Object.getOwnPropertyDescriptor(o, 'c');
  var parts = [];
  if ('value' in d) parts.push('value=' + d.value);
  if ('get' in d) parts.push('get=' + (d.get ? d.get.name : d.get));
  if ('set' in d) parts.push('set=' + (d.set ? d.set.name : d.set));
  print(Object.keys(o).join(','), parts.join(' '));
}

var k = 'c';
var o1 = {
  get c() {
    return 'g1';
  },
  [k]: 5,
  get c() {
    return 'g2';
  },
};
show(o1);
print(o1.c);
// CHECK: c get=get c set=undefined
// CHECK-NEXT: g2
var o2 = {
  get c() {
    return 'g1';
  },
  ...{c: 5},
  get c() {
    return 'g2';
  },
};
show(o2);
print(o2.c);
// CHECK-NEXT: c get=get c set=undefined
// CHECK-NEXT: g2

// The setter replaces the data property, so the getter is gone.
show({
  get c() {},
  [k]: 5,
  set c(v) {},
});
// CHECK-NEXT: c get=undefined set=set c

// A computed key with a different name still yields both accessors.
show({
  a: 0,
  get c() {},
  [k + 'x']: 5,
  set c(v) {},
});
// CHECK-NEXT: a,c,cx get=get c set=set c

show({
  get c() {},
  [k]: 5,
  c: 6,
});
// CHECK-NEXT: c value=6
show({
  c: 1,
  [k]: 2,
  get c() {},
});
// CHECK-NEXT: c get=get c set=undefined
show({
  get c() {},
  b: 1,
  [k]: 2,
  set c(v) {},
});
// CHECK-NEXT: c,b get=undefined set=set c

// A data property between accessors of opposite kinds replaces the first
// one, also when the computed key or spread comes elsewhere.
var x = 'z';
show({
  get c() {},
  c: 1,
  set c(v) {},
  [x]: 0,
});
// CHECK-NEXT: c,z get=undefined set=set c
show({
  set c(v) {},
  c: 1,
  get c() {},
  ...{},
});
// CHECK-NEXT: c get=get c set=undefined

// The accessors work.
var o = {
  get c() {
    return this._c;
  },
  [k + 'x']: 0,
  set c(v) {
    this._c = v * 2;
  },
};
o.c = 21;
print(o.c);
// CHECK-NEXT: 42
