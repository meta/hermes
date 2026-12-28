/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// More cases of json-stringify-array-fast-path.js: user code changes an array
// or its prototype chain while JSON.stringify serializes it.
// Each case changes only its own array, or deletes what it added to
// Array.prototype, so that the fast path stays enabled for the next case.
// Some cases, such as `parent-null`, `sealed` and `frozen`, print the same
// output whichever path serializes the rest of the array: they check only the
// result.

// `parent-own-element`: the array gets a parent with elements. An own element
// comes before the hole, and hides the element of the parent at its index.
var arr = [{toJSON() {
  Object.setPrototypeOf(arr, {1: 99, 2: 42});
  return 0;
}}, 1, , 3];
print(JSON.stringify(arr));
// CHECK: [0,1,42,3]

// `parent-after-hole`: the parent changes after a hole that was not inherited.
var arr = [{toJSON() { return 0; }}, ,
           {toJSON() { Object.setPrototypeOf(arr, {3: 42}); return 1; }}, , 4];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,1,42,4]

// `parent-proxy`: the parent becomes a Proxy, in the valueOf of a wrapper
// object. Every later hole must reach the Proxy, with the array as receiver.
var num = new Number(0);
var arr = [num, 1, , , 4];
var keys = [];
num.valueOf = function () {
  Object.setPrototypeOf(arr, new Proxy({}, {
    get(target, key, receiver) {
      keys.push(key, typeof key, receiver === arr);
      return key === '2' ? 42 : 9;
    }
  }));
  return 0;
};
print(JSON.stringify(arr), keys.join());
// CHECK-NEXT: [0,1,42,9,4] 2,string,true,3,string,true

// `parent-null`: the array loses its parent.
var arr = [{toJSON() { Object.setPrototypeOf(arr, null); return 0; }}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,2]

// `sealed`: sealing changes the property flags of the array, but not the values
// of its elements.
var arr = [{toJSON() { Object.seal(arr); return 0; }}, 1, , 3];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,1,null,3]

// `sealed-proto-data`: as `sealed`, and an element is added to Array.prototype.
var arr = [{toJSON() {
  Object.seal(arr);
  Array.prototype[2] = 42;
  return 0;
}}, 1, , 3];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,1,42,3]
delete Array.prototype[2];
Array.prototype.length = 0;

// `frozen`: as `sealed`, with Object.freeze, which also makes `length`
// read-only.
var arr = [{toJSON() { Object.freeze(arr); return 0; }}, 1, , 3];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,1,null,3]

// `many-holes`: holes before any user code, and several in a row.
var arr = [, 1, {toJSON() { return 2; }}, , ,
           {toJSON() { Array.prototype[6] = 42; return 5; }}, , 7];
print(JSON.stringify(arr));
// CHECK-NEXT: [null,1,2,null,null,5,42,7]
delete Array.prototype[6];
Array.prototype.length = 0;

// `proxy-element`: the get trap of an element runs the user code.
var arr = [new Proxy({a: 1}, {
  get(target, key) {
    if (key === 'toJSON')
      Array.prototype[1] = 42;
    return target[key];
  }
}), , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [{"a":1},42,2]
delete Array.prototype[1];
Array.prototype.length = 0;

// `accessor-on-element`: a getter replaces an element that is not a hole.
var arr = [{toJSON() {
  Object.defineProperty(arr, 1, {get() { return 42; }, configurable: true});
  return 0;
}}, 1, 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]

// `delete-element`: deleting an element shows the one in Array.prototype.
var arr = [{toJSON() {
  delete arr[1];
  Array.prototype[1] = 42;
  return 0;
}}, 1, 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,42,2]
delete Array.prototype[1];
Array.prototype.length = 0;

// `refilled`: new storage that contains the same indexes.
var arr = [{toJSON() {
  arr.length = 0;
  arr[0] = 8;
  arr[1] = 7;
  return 0;
}}, 1];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,7]

// `undefined-result`: toJSON makes the change and returns undefined.
var arr = [{toJSON() { Array.prototype[1] = 42; }}, , 2];
print(JSON.stringify(arr));
// CHECK-NEXT: [null,42,2]
delete Array.prototype[1];
Array.prototype.length = 0;

// `element-throws`: an exception in toJSON ends the serialization.
var arr = [1, {toJSON() { throw new Error('element'); }}, 2];
try {
  print(JSON.stringify(arr));
} catch (e) {
  print('caught', e.message);
}
// CHECK-NEXT: caught element

// `moved-values`: the storage moves to index 2, keeping 3 elements. This case
// fails without the check of the begin index, if the cases above left the fast
// path enabled.
var arr = [{toJSON() {
  arr.length = 0;
  for (var i = 2; i < 5; ++i)
    arr[i] = i;
  return 0;
}}, 'a', 'b'];
print(JSON.stringify(arr));
// CHECK-NEXT: [0,null,2]
