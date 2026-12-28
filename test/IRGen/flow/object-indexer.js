/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -O0 -typed -dump-ir -Xdump-functions=main %s | %FileCheckOrRegen %s --match-full-lines

return function main() {
  let d: {[string]: number} = {a: 1};
  // Read lowers to a dynamic load plus a checked cast to number.
  let n: number = d["x"];
  // Write lowers to a dynamic store.
  d["y"] = 3;
  // A function read from an indexer can be called: the callee is narrowed
  // from `(() => number) | void` to `() => number` before the call.
  let f: {[string]: () => number} = {};
  let r: number = f["g"]();
  // Dot access lowers identically to computed access on an indexer object.
  let dn: number = d.x;
  d.y = 4;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: untypedFunction]

// CHECK:scope %VS1 [d: uninit|object, n: number, f: uninit|object, r: number, dn: number]

// CHECK:function main(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.d]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.n]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.f]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.r]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.dn]: number
// CHECK-NEXT:  %7 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:       DefineOwnPropertyInst 1: uint31, %7: object, "a": string, true: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: object, [%VS1.d]: uninit|object
// CHECK-NEXT:  %10 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.d]: uninit|object
// CHECK-NEXT:  %11 = ThrowIfInst (:object) %10: uninit|object, type(uninit)
// CHECK-NEXT:  %12 = LoadPropertyInst (:undefined|number) %11: object, "x": string
// CHECK-NEXT:  %13 = CheckedTypeCastInst (:number) %12: undefined|number, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: number, [%VS1.n]: number
// CHECK-NEXT:  %15 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.d]: uninit|object
// CHECK-NEXT:  %16 = ThrowIfInst (:object) %15: uninit|object, type(uninit)
// CHECK-NEXT:        StorePropertyStrictInst 3: uint31, %16: object, "y": string
// CHECK-NEXT:  %18 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %19 = UnionNarrowTrustedInst (:exactObject()) %18: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: exactObject(), [%VS1.f]: uninit|object
// CHECK-NEXT:  %21 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.f]: uninit|object
// CHECK-NEXT:  %22 = ThrowIfInst (:object) %21: uninit|object, type(uninit)
// CHECK-NEXT:  %23 = LoadPropertyInst (:undefined|function(() => number)) %22: object, "g": string
// CHECK-NEXT:  %24 = CheckedTypeCastInst (:function(() => number)) %23: undefined|function(() => number), type(function(() => number))
// CHECK-NEXT:  %25 = CallInst [njsf] (:number) %24: function(() => number), empty: any, false: boolean, empty: any, undefined: undefined, %22: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: number, [%VS1.r]: number
// CHECK-NEXT:  %27 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.d]: uninit|object
// CHECK-NEXT:  %28 = ThrowIfInst (:object) %27: uninit|object, type(uninit)
// CHECK-NEXT:  %29 = LoadPropertyInst (:undefined|number) %28: object, "x": string
// CHECK-NEXT:  %30 = CheckedTypeCastInst (:number) %29: undefined|number, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %30: number, [%VS1.dn]: number
// CHECK-NEXT:  %32 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.d]: uninit|object
// CHECK-NEXT:  %33 = ThrowIfInst (:object) %32: uninit|object, type(uninit)
// CHECK-NEXT:        StorePropertyStrictInst 4: uint31, %33: object, "y": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
