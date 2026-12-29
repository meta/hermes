/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-ir %s | %FileCheck --match-full-lines %s

// Every value but NaN is equal to itself, also an object, and comparing it has
// no side effects.

globalThis.object = function object() {
  let x = {};
  return [x === x, x !== x, x == x, x != x];
};
// CHECK-LABEL:function object(): object
// CHECK:{{.*}}DefineOwnInDenseArrayInst true: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst false: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst true: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst false: boolean, {{.*}}
// CHECK:function_end

globalThis.functionOrUndefined = function functionOrUndefined(p) {
  let x = p ? function () {} : undefined;
  return [x === x, x !== x, x == x, x != x];
};
// CHECK-LABEL:function functionOrUndefined(p: any): object
// CHECK:{{.*}}DefineOwnInDenseArrayInst true: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst false: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst true: boolean, {{.*}}
// CHECK-NEXT:{{.*}}DefineOwnInDenseArrayInst false: boolean, {{.*}}
// CHECK:function_end

// A parameter can be NaN.
globalThis.param = function param(x) {
  return [x === x, x !== x, x == x, x != x];
};
// CHECK-LABEL:function param(x: any): object
// CHECK:{{.*}} = BinaryStrictlyEqualInst (:boolean) [[X:%[0-9]+]]: any, [[X]]: any
// CHECK:{{.*}} = BinaryStrictlyNotEqualInst (:boolean) [[X]]: any, [[X]]: any
// CHECK:{{.*}} = BinaryEqualInst (:boolean) [[X]]: any, [[X]]: any
// CHECK:{{.*}} = BinaryNotEqualInst (:boolean) [[X]]: any, [[X]]: any
// CHECK:function_end

// These convert the object to a primitive value, twice, so the result can be
// anything.
globalThis.relational = function relational() {
  let x = {};
  return [x < x, x <= x, x > x, x >= x];
};
// CHECK-LABEL:function relational(): object
// CHECK:{{.*}} = BinaryLessThanInst (:boolean) [[X:%[0-9]+]]: object, [[X]]: object
// CHECK:{{.*}} = BinaryLessThanOrEqualInst (:boolean) [[X]]: object, [[X]]: object
// CHECK:{{.*}} = BinaryGreaterThanInst (:boolean) [[X]]: object, [[X]]: object
// CHECK:{{.*}} = BinaryGreaterThanOrEqualInst (:boolean) [[X]]: object, [[X]]: object
// CHECK:function_end
