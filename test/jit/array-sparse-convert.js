/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xhermes-internal-test-methods -Xjit=off %s > %t.int
// RUN: %hermes -fno-inline -Xhermes-internal-test-methods -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=64 %s > %t.force && diff %t.int %t.force
// RUN: %hermes -fno-inline -Xhermes-internal-test-methods -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=64 -Xjit-emit-asserts -Xjit-emit-type-asserts %s > %t.forcea && diff %t.int %t.forcea
// RUN: %hermes -fno-inline -Xhermes-internal-test-methods -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xjit-recompile-threshold=64 %s > %t.warm && diff %t.int %t.warm
// RUN: %FileCheck --match-full-lines %s < %t.force
// RUN: %hermes -fno-inline -dump-bytecode %s | %FileCheck --check-prefix=BC %s
// REQUIRES: jit

// The inline element loads and stores of the JIT on an array that becomes
// sparse after the code was compiled. The loads do not test for a sparse array.
// They must fail their range test and go to the runtime, because the dense
// range of a sparse array is empty. The store does test for one: the mask of
// its test of the class flags has the flag of a sparse array.
//
// That the inline code is there is checked by
// x86-64/array-sparse-convert-emitted.js and
// array-sparse-convert-emitted-arm64.js, which compile this file.

var isSparse = HermesInternal.isSparseArray;

// Load the element at i, store value there, and load it again with element 1,
// whose index is a constant.
function access(arr, i, value) {
  var before = arr[i];
  arr[i] = value;
  return before + " " + arr[i] + " " + arr[1];
}

// Return a dense array that access() has used many times. The hole at the start
// matters: element i is not entry i when the array becomes sparse.
function createWarm() {
  var arr = [, 1, 2, 3];
  for (var i = 0; i < 100; ++i) access(arr, 1 + (i % 3), 1 + (i % 3));
  return arr;
}

var arr = createWarm();
print(isSparse(arr), access(arr, 2, 20), access(arr, 0, 5), access(arr, 9, 6));
// CHECK: false 2 20 1 undefined 5 1 undefined 6 1

// A far write, by the store in access(). The load after it is already one from
// a sparse array.
arr = createWarm();
print(access(arr, 5000000, 9), isSparse(arr), arr.length);
// CHECK-NEXT: undefined 9 1 true 5000001
print(access(arr, 1, 10), access(arr, 2, 20), access(arr, 3, 30));
// CHECK-NEXT: 1 10 10 2 20 10 3 30 10
print(access(arr, 0, 5), access(arr, 4, 6), access(arr, 5000000, 7));
// CHECK-NEXT: undefined 5 10 undefined 6 10 9 7 10
print(Object.entries(arr).join(" "));
// CHECK-NEXT: 0,5 1,10 2,20 3,30 4,6 5000000,7

// Other attributes: an accessor at the constant index, and an element that is
// read-only.
arr = createWarm();
var log = "";
Object.defineProperty(arr, 1, {
  get() {
    log += " get";
    return "x";
  },
  set(value) {
    log += " set " + value;
  }
});
Object.defineProperty(arr, 2, {writable: false});
print(isSparse(arr), access(arr, 3, 30), access(arr, 2, 20));
// CHECK-NEXT: true 3 30 x 2 2 x
print(access(arr, 1, 10) + ":" + log);
// CHECK-NEXT: x x x: get get get set 10 get get
print(access(arr, 0, 5), access(arr, 4, 6), Object.keys(arr).join());
// CHECK-NEXT: undefined 5 x undefined 6 x 0,1,2,3,4

// Only sparse arrays, long enough for the function to stop recording what it
// sees, then a dense array again.
var last;
for (var i = 0; i < 300; ++i) last = access(arr, 3, i);
print(last, arr[3]);
// CHECK-NEXT: 298 299 x 299
arr = createWarm();
print(isSparse(arr), access(arr, 3, 30), access(arr, 1, 10));
// CHECK-NEXT: false 3 30 1 1 10 10

// BC-LABEL:Function<access>({{.*}}
// BC: GetByVal
// BC: PutByVal
// BC: GetByVal
// BC: GetByIndex
