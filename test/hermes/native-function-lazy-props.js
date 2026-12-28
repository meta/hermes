/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// A native function defines its "length" and "name" properties on its first
// use as an object. A program must not be able to tell: whatever the first
// use is, the function has to look as if it had both properties from the
// start, "length" before "name". Each case below takes a built-in that
// nothing has touched yet and makes a different operation the first use.

function desc(f, key) {
  var d = Object.getOwnPropertyDescriptor(f, key);
  if (d === undefined) return 'undefined';
  return JSON.stringify(d.value) + (d.writable ? ' W' : ' -') +
      (d.enumerable ? 'E' : '-') + (d.configurable ? 'C' : '-');
}
function keys(f) {
  return Reflect.ownKeys(f).map(String).join();
}

print('own keys');
// CHECK-LABEL: own keys
print(keys(Math.abs));
// CHECK-NEXT: length,name
print(Object.getOwnPropertyNames(Math.acos).join());
// CHECK-NEXT: length,name
// Neither property is enumerable, so an enumeration as the first use finds
// nothing, and both are there afterwards.
print(Object.keys(Math.acosh).length, keys(Math.acosh));
// CHECK-NEXT: 0 length,name
for (var k in Math.asin) print('enumerable', k);
print(keys(Math.asin));
// CHECK-NEXT: length,name
print(JSON.stringify(Object.entries(Math.asinh)), keys(Math.asinh));
// CHECK-NEXT: [] length,name

print('reads');
// CHECK-LABEL: reads
print(Math.atan2.length, Math.atan2.name);
// CHECK-NEXT: 2 atan2
print(Math.atanh.name, Math.atanh.length);
// CHECK-NEXT: atanh 1
print(desc(Math.cbrt, 'name'), '|', desc(Math.cbrt, 'length'));
// CHECK-NEXT: "cbrt" --C | 1 --C
print(desc(Math.ceil, 'length'), '|', desc(Math.ceil, 'name'));
// CHECK-NEXT: 1 --C | "ceil" --C
// Called through a captured function: reading Math.clz32.hasOwnProperty
// would be the first use.
var hasOwn = Object.prototype.hasOwnProperty;
var isEnum = Object.prototype.propertyIsEnumerable;
var bind = Function.prototype.bind;
print(Reflect.apply(hasOwn, Math.clz32, ['name']), 'length' in Math.cos);
// CHECK-NEXT: true true
print(Object.hasOwn(Math.cosh, 'length'), Object.hasOwn(Math.cosh, 'x'));
// CHECK-NEXT: true false
print(Math.exp['na' + 'me'], Math.expm1['len' + 'gth']);
// CHECK-NEXT: exp 1
print(Reflect.apply(isEnum, Math.floor, ['name']), keys(Math.floor));
// CHECK-NEXT: false length,name
// An inherited property as the first use.
print(Math.sign.call(null, -3), keys(Math.sign));
// CHECK-NEXT: -1 length,name
print(typeof Math.fround.call, Math.fround.missing, keys(Math.fround));
// CHECK-NEXT: function undefined length,name
print(String(Math.hypot));
// CHECK-NEXT: function hypot() { [native code] }
var bound = Reflect.apply(bind, Math.imul, [null, 3]);
print(bound.name, bound.length, bound(5));
// CHECK-NEXT: bound imul 1 15

print('writes');
// CHECK-LABEL: writes
Math.log.extra = 1;
print(keys(Math.log), Math.log.extra);
// CHECK-NEXT: length,name,extra 1
Math.log10.name = 'ignored';
Math.log10.length = 99;
print(Math.log10.name, Math.log10.length, keys(Math.log10));
// CHECK-NEXT: log10 1 length,name
(function () {
  'use strict';
  try {
    Math.log1p.name = 'x';
  } catch (e) {
    print(e.constructor.name, desc(Math.log1p, 'name'));
  }
})();
// CHECK-NEXT: TypeError "log1p" --C
print(delete Math.log2.name, keys(Math.log2), Math.log2.name === '');
// CHECK-NEXT: true length true
print(delete Math.max.length, keys(Math.max), Math.max.length);
// CHECK-NEXT: true name 0
print(delete Math.min.other, keys(Math.min));
// CHECK-NEXT: true length,name
Object.defineProperty(Math.pow, 'name', {value: 'renamed'});
print(desc(Math.pow, 'name'), keys(Math.pow));
// CHECK-NEXT: "renamed" --C length,name
Object.defineProperty(Math.random, 'tag', {value: 1, enumerable: true});
print(keys(Math.random), desc(Math.random, 'tag'));
// CHECK-NEXT: length,name,tag 1 -E-
Math.round[Symbol.for('s')] = 1;
print(keys(Math.round));
// CHECK-NEXT: length,name,Symbol(s)
Number.isFinite[0] = 'indexed';
print(keys(Number.isFinite));
// CHECK-NEXT: 0,length,name
print(Reflect.set({}, 'name', 'x', Math.sin), desc(Math.sin, 'name'));
// CHECK-NEXT: false "sin" --C
print(Reflect.set({}, 'fresh', 2, Math.sinh), keys(Math.sinh));
// CHECK-NEXT: true length,name,fresh
Object.assign(Math.sqrt, {a: 1, b: 2});
print(keys(Math.sqrt));
// CHECK-NEXT: length,name,a,b

print('integrity');
// CHECK-LABEL: integrity
Object.freeze(Math.tan);
print(Object.isFrozen(Math.tan), desc(Math.tan, 'name'), keys(Math.tan));
// CHECK-NEXT: true "tan" --- length,name
Object.seal(Math.tanh);
print(Object.isSealed(Math.tanh), desc(Math.tanh, 'length'));
// CHECK-NEXT: true 1 ---
Object.preventExtensions(Math.trunc);
Math.trunc.extra = 1;
print(Object.isExtensible(Math.trunc), keys(Math.trunc), Math.trunc.name);
// CHECK-NEXT: false length,name trunc
print(Object.isFrozen(JSON.parse), Object.isSealed(JSON.stringify));
// CHECK-NEXT: false false

print('prototype');
// CHECK-LABEL: prototype
// Changing the prototype does not define the properties. They must still
// appear, and the function must keep the new prototype.
var proto = {inherited: 'yes', name: 'shadowed'};
Object.setPrototypeOf(Reflect.has, proto);
print(Reflect.has.inherited, Reflect.has.name, keys(Reflect.has));
// CHECK-NEXT: yes has length,name
print(Object.getPrototypeOf(Reflect.has) === proto);
// CHECK-NEXT: true
Object.setPrototypeOf(Reflect.get, null);
print(keys(Reflect.get), Object.getPrototypeOf(Reflect.get));
// CHECK-NEXT: length,name null
print(Reflect.get.call, Reflect.get({q: 5}, 'q'));
// CHECK-NEXT: undefined 5
Reflect.ownKeys.__proto__ = proto;
print(Reflect.ownKeys.inherited, Reflect.ownKeys.length);
// CHECK-NEXT: yes 1
// A function that is the prototype of another object: a lookup that goes
// through it must find its properties.
var child = Object.create(Reflect.apply);
print(child.name, child.length, 'name' in child);
// CHECK-NEXT: apply 3 true
var child2 = Object.create(Reflect.construct);
print(Object.getOwnPropertyNames(child2).length, child2.length);
// CHECK-NEXT: 0 2

print('accessors');
// CHECK-LABEL: accessors
var getter = Object.getOwnPropertyDescriptor(Map.prototype, 'size').get;
print(getter.name, getter.length, keys(getter));
// CHECK-NEXT: get size 0 length,name
var d = Object.getOwnPropertyDescriptor(Object.prototype, '__proto__');
print(keys(d.set), d.set.name, d.set.length);
// CHECK-NEXT: length,name set __proto__ 1
print(keys(Array.prototype[Symbol.iterator]));
// CHECK-NEXT: length,name
print(Symbol.prototype[Symbol.toPrimitive].name);
// CHECK-NEXT: [Symbol.toPrimitive]
print(Array.prototype.values === Array.prototype[Symbol.iterator]);
// CHECK-NEXT: true

print('errors');
// CHECK-LABEL: errors
// The name of a native frame in a stack trace.
try {
  [].reduceRight();
} catch (e) {
  print(e.stack.split('\n')[1].trim());
}
// CHECK-NEXT: at reduceRight (native)
try {
  new Date.now();
} catch (e) {
  print(e.constructor.name, Date.now.name);
}
// CHECK-NEXT: TypeError now

print('heap');
// CHECK-LABEL: heap
// A function that stays lazy across collections keeps its name.
var junk = [];
for (var i = 0; i < 200000; ++i) junk[i & 1023] = {i: i, s: 'x' + i};
print(String.prototype.padEnd.name, String.prototype.padStart.length);
// CHECK-NEXT: padEnd 1
print(keys(globalThis.parseFloat), keys(isNaN));
// CHECK-NEXT: length,name length,name
// The name of an accessor function is a symbol that nothing but the lazy
// function refers to. No function with either of these names has had its
// properties defined.
if (typeof gc === 'function') gc();
var dotAllGetter =
    Object.getOwnPropertyDescriptor(RegExp.prototype, 'dotAll').get;
var bufGetter =
    Object.getOwnPropertyDescriptor(DataView.prototype, 'buffer').get;
if (typeof gc === 'function') gc();
print(dotAllGetter.name, '|', bufGetter.name);
// CHECK-NEXT: get dotAll | get buffer

print('done');
// CHECK-LABEL: done
