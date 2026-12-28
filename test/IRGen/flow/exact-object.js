/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -O0 -typed -dump-ir -Xdump-functions=main %s | %FileCheckOrRegen %s --match-full-lines

return function main() {
  let t: {x: number} = {x: 3};
  let tx: number = t.x;
  t.x = 5;

  let t2: {x: number, y: number} = {x: 3, x: 4, y: t.x};
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: untypedFunction]

// CHECK:scope %VS1 [t: uninit|exactObject(x: number), tx: number, t2: uninit|exactObject(x: number, y: number)]

// CHECK:function main(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.t]: uninit|exactObject(x: number)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.tx]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.t2]: uninit|exactObject(x: number, y: number)
// CHECK-NEXT:  %5 = AllocTypedObjectInst (:object) empty: any, "x": string, 3: uint31
// CHECK-NEXT:  %6 = UnionNarrowTrustedInst (:exactObject(x: number)) %5: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: exactObject(x: number), [%VS1.t]: uninit|exactObject(x: number)
// CHECK-NEXT:  %8 = LoadFrameInst (:uninit|exactObject(x: number)) %1: environment, [%VS1.t]: uninit|exactObject(x: number)
// CHECK-NEXT:  %9 = ThrowIfInst (:exactObject(x: number)) %8: uninit|exactObject(x: number), type(uninit)
// CHECK-NEXT:  %10 = PrLoadInst (:number) %9: exactObject(x: number), 0: uint31, "x": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: number, [%VS1.tx]: number
// CHECK-NEXT:  %12 = LoadFrameInst (:uninit|exactObject(x: number)) %1: environment, [%VS1.t]: uninit|exactObject(x: number)
// CHECK-NEXT:  %13 = ThrowIfInst (:exactObject(x: number)) %12: uninit|exactObject(x: number), type(uninit)
// CHECK-NEXT:        PrStoreInst 5: uint31, %13: exactObject(x: number), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:  %15 = LoadFrameInst (:uninit|exactObject(x: number)) %1: environment, [%VS1.t]: uninit|exactObject(x: number)
// CHECK-NEXT:  %16 = ThrowIfInst (:exactObject(x: number)) %15: uninit|exactObject(x: number), type(uninit)
// CHECK-NEXT:  %17 = PrLoadInst (:number) %16: exactObject(x: number), 0: uint31, "x": string
// CHECK-NEXT:  %18 = AllocTypedObjectInst (:object) empty: any, "x": string, 4: uint31, "y": string, %17: number
// CHECK-NEXT:  %19 = UnionNarrowTrustedInst (:exactObject(x: number, y: number)) %18: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: exactObject(x: number, y: number), [%VS1.t2]: uninit|exactObject(x: number, y: number)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
