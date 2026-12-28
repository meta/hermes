/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=f -Werror -O0 -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

(function() {

return function f(x: any, n: number) {
  // These need CheckedTypeCast on the result of binary ops.
  n += x;
  n -= x;
}

});

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [f: function((any=, number) => any)]

// CHECK:scope %VS1 [x: any, n: number]

// CHECK:function f(x: any, n: number): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.x]: any
// CHECK-NEXT:  %4 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: number, [%VS1.n]: number
// CHECK-NEXT:  %6 = LoadFrameInst (:number) %1: environment, [%VS1.n]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:any) %1: environment, [%VS1.x]: any
// CHECK-NEXT:  %8 = BinaryAddInst (:any) %6: number, %7: any
// CHECK-NEXT:  %9 = CheckedTypeCastInst (:number) %8: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: number, [%VS1.n]: number
// CHECK-NEXT:  %11 = LoadFrameInst (:number) %1: environment, [%VS1.n]: number
// CHECK-NEXT:  %12 = LoadFrameInst (:any) %1: environment, [%VS1.x]: any
// CHECK-NEXT:  %13 = BinarySubtractInst (:any) %11: number, %12: any
// CHECK-NEXT:  %14 = CheckedTypeCastInst (:number) %13: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: number, [%VS1.n]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
