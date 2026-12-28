/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O0 -Xdump-functions=main -fno-std-globals -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

'use strict';

function main() {
  let s: string = "hello";
  let len: number = s.length;
  let c: string = s[0];
  print(s, len, c);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: untypedFunction]

// CHECK:scope %VS1 [s: string, len: number, c: string]

// CHECK:function main(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS1.s]: string
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.len]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS1.c]: string
// CHECK-NEXT:       StoreFrameInst %1: environment, "hello": string, [%VS1.s]: string
// CHECK-NEXT:  %6 = LoadFrameInst (:string) %1: environment, [%VS1.s]: string
// CHECK-NEXT:  %7 = LoadPropertyInst (:number) %6: string, "length": string
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: number, [%VS1.len]: number
// CHECK-NEXT:  %9 = LoadFrameInst (:string) %1: environment, [%VS1.s]: string
// CHECK-NEXT:  %10 = LoadPropertyInst (:undefined|string) %9: string, 0: uint31
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:string) %10: undefined|string, type(string)
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: string, [%VS1.c]: string
// CHECK-NEXT:  %13 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %14 = LoadFrameInst (:string) %1: environment, [%VS1.s]: string
// CHECK-NEXT:  %15 = LoadFrameInst (:number) %1: environment, [%VS1.len]: number
// CHECK-NEXT:  %16 = LoadFrameInst (:string) %1: environment, [%VS1.c]: string
// CHECK-NEXT:  %17 = CallInst (:any) %13: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %14: string, %15: number, %16: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
