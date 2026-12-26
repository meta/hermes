/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xcustom-opt=typeinference,instsimplify -Xdump-functions=equal,notEqual -dump-ir %s | %FileCheck --match-full-lines %s

// == becomes === and != becomes !== if the operands have the same primitive
// type. The result must stay a boolean, because the variable that captures it
// is one.

globalThis.equal = function equal(a, b) {
  let x = !a == !b;
  return () => x;
};
// CHECK-LABEL:function equal(a: any, b: any): untypedFunction
// CHECK:  [[X:%[0-9]+]] = BinaryStrictlyEqualInst (:boolean) %{{[0-9]+}}: boolean, %{{[0-9]+}}: boolean
// CHECK-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[X]]: boolean, [{{.*}}.x]: undefined|boolean
// CHECK:function_end

globalThis.notEqual = function notEqual(a, b) {
  let x = !a != !b;
  return () => x;
};
// CHECK-LABEL:function notEqual(a: any, b: any): untypedFunction
// CHECK:  [[X:%[0-9]+]] = BinaryStrictlyNotEqualInst (:boolean) %{{[0-9]+}}: boolean, %{{[0-9]+}}: boolean
// CHECK-NEXT:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[X]]: boolean, [{{.*}}.x]: undefined|boolean
// CHECK:function_end
