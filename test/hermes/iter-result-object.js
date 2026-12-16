/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// The objects the built-in iterators return from next() are created from a
// shared hidden class. They must still be ordinary objects: own data
// properties "value" and "done", in that order, writable, enumerable and
// configurable, with Object.prototype as the prototype, and independent of
// each other.

function show(r) {
  print(
      Object.keys(r).join(),
      JSON.stringify(Object.getOwnPropertyDescriptors(r)),
      Object.getPrototypeOf(r) === Object.prototype,
      Object.isExtensible(r));
}

var ai = [1.5][Symbol.iterator]();
show(ai.next());
show(ai.next());
// CHECK:value,done {"value":{"value":1.5,"writable":true,"enumerable":true,"configurable":true},"done":{"value":false,"writable":true,"enumerable":true,"configurable":true}} true true
// CHECK-NEXT:value,done {"value":{"writable":true,"enumerable":true,"configurable":true},"done":{"value":true,"writable":true,"enumerable":true,"configurable":true}} true true

var mi = new Map([['k', 'v']])[Symbol.iterator]();
show(mi.next());
show(mi.next());
// CHECK-NEXT:value,done {"value":{"value":["k","v"],"writable":true,"enumerable":true,"configurable":true},"done":{"value":false,"writable":true,"enumerable":true,"configurable":true}} true true
// CHECK-NEXT:value,done {"value":{"writable":true,"enumerable":true,"configurable":true},"done":{"value":true,"writable":true,"enumerable":true,"configurable":true}} true true

show(new Set(['s']).values().next());
// CHECK-NEXT:value,done {"value":{"value":"s","writable":true,"enumerable":true,"configurable":true},"done":{"value":false,"writable":true,"enumerable":true,"configurable":true}} true true

show('a'[Symbol.iterator]().next());
// CHECK-NEXT:value,done {"value":{"value":"a","writable":true,"enumerable":true,"configurable":true},"done":{"value":false,"writable":true,"enumerable":true,"configurable":true}} true true

// Changing one result does not change the next one.
var r1 = [1][Symbol.iterator]().next();
r1.extra = 1;
delete r1.value;
r1.done = 'changed';
Object.setPrototypeOf(r1, null);
print(Object.keys(r1).join(), r1.done, r1.extra);
// CHECK-NEXT:done,extra changed 1
var r2 = [2][Symbol.iterator]().next();
show(r2);
// CHECK-NEXT:value,done {"value":{"value":2,"writable":true,"enumerable":true,"configurable":true},"done":{"value":false,"writable":true,"enumerable":true,"configurable":true}} true true

// One property access site reads results and object literals alike. (That
// they share a hidden class is checked by IterResultObjectClassTest in
// unittests/VMRuntime/OperationsTest.cpp.)
function valueOrDone(o) {
  return o.done ? 100 : o.value;
}
var s = 0;
var it = [1, 2, 3][Symbol.iterator]();
for (var i = 0; i < 4; ++i) {
  s += valueOrDone(it.next());
  s += valueOrDone({value: 10, done: false});
}
print(s);
// CHECK-NEXT:146

// for-of and destructuring use the same objects.
var sum = 0;
for (var x of new Set([1, 2, 3]))
  sum += x;
var [a, b] = new Map([[1, 2], [3, 4]]).keys();
print(sum, a, b);
// CHECK-NEXT:6 1 3
