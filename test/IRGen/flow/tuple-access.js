/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -fno-std-globals -typed -dump-ir -Xdump-functions=main %s | %FileCheckOrRegen %s --match-full-lines

'use strict';

return function main() {
  let x: [number, bool] = [1, true]
  let y: number = x[0]
  let z: bool = x[1]
  x[0] = 2;
  x[1] = false;
  let l: number = x.length;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: untypedFunction]

// CHECK:scope %VS1 [x: uninit|tuple(number, boolean), y: number, z: boolean, l: number]

// CHECK:function main(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.y]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, false: boolean, [%VS1.z]: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.l]: number
// CHECK-NEXT:  %6 = AllocTypedObjectInst (:object) empty: any, "0": string, 1: uint31, "1": string, true: boolean
// CHECK-NEXT:  %7 = UnionNarrowTrustedInst (:tuple(number, boolean)) %6: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: tuple(number, boolean), [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %9 = LoadFrameInst (:uninit|tuple(number, boolean)) %1: environment, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %10 = ThrowIfInst (:tuple(number, boolean)) %9: uninit|tuple(number, boolean), type(uninit)
// CHECK-NEXT:  %11 = PrLoadInst (:number) %10: tuple(number, boolean), 0: uint31, "0": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: number, [%VS1.y]: number
// CHECK-NEXT:  %13 = LoadFrameInst (:uninit|tuple(number, boolean)) %1: environment, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %14 = ThrowIfInst (:tuple(number, boolean)) %13: uninit|tuple(number, boolean), type(uninit)
// CHECK-NEXT:  %15 = PrLoadInst (:boolean) %14: tuple(number, boolean), 1: uint31, "1": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: boolean, [%VS1.z]: boolean
// CHECK-NEXT:  %17 = LoadFrameInst (:uninit|tuple(number, boolean)) %1: environment, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %18 = ThrowIfInst (:tuple(number, boolean)) %17: uninit|tuple(number, boolean), type(uninit)
// CHECK-NEXT:        PrStoreInst 2: uint31, %18: tuple(number, boolean), 0: uint31, "0": string, true: boolean
// CHECK-NEXT:  %20 = LoadFrameInst (:uninit|tuple(number, boolean)) %1: environment, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %21 = ThrowIfInst (:tuple(number, boolean)) %20: uninit|tuple(number, boolean), type(uninit)
// CHECK-NEXT:        PrStoreInst false: boolean, %21: tuple(number, boolean), 1: uint31, "1": string, true: boolean
// CHECK-NEXT:  %23 = LoadFrameInst (:uninit|tuple(number, boolean)) %1: environment, [%VS1.x]: uninit|tuple(number, boolean)
// CHECK-NEXT:  %24 = ThrowIfInst (:tuple(number, boolean)) %23: uninit|tuple(number, boolean), type(uninit)
// CHECK-NEXT:        StoreFrameInst %1: environment, 2: uint31, [%VS1.l]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
