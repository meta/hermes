/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -dump-ra -dump-register-interval %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHINT %s
// RUN: %shermes -O -dump-ra %s | %FileCheckOrRegen --match-full-lines %s

// Test BB ordering of allocated code.

"use strict";

function bench (lc, fc) {
    var n, fact;
    var res = 0;
    while (--lc >= 0) {
        n = fc;
        fact = n;
        while (--n > 1)
            fact *= n;
        res += fact;
    }
    return res;
}

print(bench(4e6, 100))

// Auto-generated content below. Please do not modify manually.

// CHINT:function global(): any
// CHINT-NEXT:%BB0:
// CHINT-NEXT:            %0            = DeclareGlobalVarInst "bench": string
// CHINT-NEXT:  {loc0}    %1 [2...6)    = LIRGetGlobalObjectInst (:object)
// CHINT-NEXT:  {loc1}    %2 [3...4)    = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %bench(): functionCode(untyped)
// CHINT-NEXT:            %3            = StorePropertyStrictInst %2: untypedFunction, %1: object, "bench": string
// CHINT-NEXT:  {loc1}    %4 [5...11)   = TryLoadGlobalPropertyInst (:any) %1: object, "print": string
// CHINT-NEXT:  {loc0}    %5 [6...10)   = LoadPropertyInst (:any) %1: object, "bench": string
// CHINT-NEXT:  {np2}     %6 [7...10)   = LIRLoadConstInst (:number) 100: number
// CHINT-NEXT:  {np1}     %7 [8...10)   = LIRLoadConstInst (:number) 4000000: number
// CHINT-NEXT:  {np0}     %8 [9...11)   = LIRLoadConstInst (:undefined) undefined: undefined
// CHINT-NEXT:  {loc0}    %9 [10...11)  = CallInst (:any) %5: any, empty: any, false: boolean, empty: any, %8: undefined, %8: undefined, %7: number, %6: number
// CHINT-NEXT:  {loc0}   %10 [11...12)  = CallInst (:any) %4: any, empty: any, false: boolean, empty: any, %8: undefined, %8: undefined, %9: any
// CHINT-NEXT:           %11            = ReturnInst %10: any
// CHINT-NEXT:function_end

// CHINT:function bench(lc: any, fc: any): string|number
// CHINT-NEXT:%BB0:
// CHINT-NEXT:  {loc2}    %0 [1...35)   = LoadParamInst (:any) %fc: any
// CHINT-NEXT:  {loc0}    %1 [2...3)    = LoadParamInst (:any) %lc: any
// CHINT-NEXT:  {loc1}    %2 [3...8)    = UnaryDecInst (:number|bigint) %1: any
// CHINT-NEXT:  {np2}     %3 [4...35)   = LIRLoadConstInst (:number) 0: number
// CHINT-NEXT:  {np0}     %4 [5...10)   = BinaryGreaterThanOrEqualInst (:boolean) %2: number|bigint, %3: number
// CHINT-NEXT:  {np1}     %5 [6...35)   = LIRLoadConstInst (:number) 1: number
// CHINT-NEXT:  {loc0}    %6 [7...10)   = MovInst (:number) %3: number
// CHINT-NEXT:  {loc1}    %7 [8...10)   = MovInst (:number|bigint) %2: number|bigint
// CHINT-NEXT:  {loc0}    %8 [9...10)   = MovInst (:number) %6: number
// CHINT-NEXT:            %9            = CondBranchInst %4: boolean, %BB1, %BB4
// CHINT-NEXT:%BB1:
// CHINT-NEXT:  {loc0}   %10 [11...29) [7...10) [32...35)  = PhiInst (:string|number) %6: number, %BB0, %31: string|number, %BB3
// CHINT-NEXT:  {loc1}   %11 [12...35) [3...10)  = PhiInst (:number|bigint) %7: number|bigint, %BB0, %32: number|bigint, %BB3
// CHINT-NEXT:  {loc4}   %12 [13...16)  = UnaryDecInst (:number|bigint) %0: any
// CHINT-NEXT:  {np0}    %13 [14...18)  = BinaryGreaterThanInst (:boolean) %12: number|bigint, %5: number
// CHINT-NEXT:  {loc3}   %14 [15...18)  = MovInst (:any) %0: any
// CHINT-NEXT:  {loc4}   %15 [16...18)  = MovInst (:number|bigint) %12: number|bigint
// CHINT-NEXT:  {loc3}   %16 [17...18)  = MovInst (:any) %14: any
// CHINT-NEXT:           %17            = CondBranchInst %13: boolean, %BB2, %BB3
// CHINT-NEXT:%BB2:
// CHINT-NEXT:  {loc3}   %18 [19...21) [15...18) [24...27)  = PhiInst (:any) %14: any, %BB1, %23: number|bigint, %BB2
// CHINT-NEXT:  {loc4}   %19 [20...27) [13...18)  = PhiInst (:number|bigint) %15: number|bigint, %BB1, %24: number|bigint, %BB2
// CHINT-NEXT:  {loc3}   %20 [21...26)  = BinaryMultiplyInst (:number|bigint) %18: any, %19: number|bigint
// CHINT-NEXT:  {loc4}   %21 [22...25)  = UnaryDecInst (:number|bigint) %19: number|bigint
// CHINT-NEXT:  {np0}    %22 [23...27)  = BinaryGreaterThanInst (:boolean) %21: number|bigint, %5: number
// CHINT-NEXT:  {loc3}   %23 [24...27)  = MovInst (:number|bigint) %20: number|bigint
// CHINT-NEXT:  {loc4}   %24 [25...27)  = MovInst (:number|bigint) %21: number|bigint
// CHINT-NEXT:  {loc3}   %25 [26...27)  = MovInst (:number|bigint) %23: number|bigint
// CHINT-NEXT:           %26            = CondBranchInst %22: boolean, %BB2, %BB3
// CHINT-NEXT:%BB3:
// CHINT-NEXT:  {loc3}   %27 [28...29) [15...18) [19...27)  = PhiInst (:any) %16: any, %BB1, %25: number|bigint, %BB2
// CHINT-NEXT:  {loc0}   %28 [29...34)  = BinaryAddInst (:string|number) %10: string|number, %27: any
// CHINT-NEXT:  {loc1}   %29 [30...33)  = UnaryDecInst (:number|bigint) %11: number|bigint
// CHINT-NEXT:  {np0}    %30 [31...35)  = BinaryGreaterThanOrEqualInst (:boolean) %29: number|bigint, %3: number
// CHINT-NEXT:  {loc0}   %31 [32...35)  = MovInst (:string|number) %28: string|number
// CHINT-NEXT:  {loc1}   %32 [33...35)  = MovInst (:number|bigint) %29: number|bigint
// CHINT-NEXT:  {loc0}   %33 [34...35)  = MovInst (:string|number) %31: string|number
// CHINT-NEXT:           %34            = CondBranchInst %30: boolean, %BB1, %BB4
// CHINT-NEXT:%BB4:
// CHINT-NEXT:  {loc0}   %35 [36...37) [7...10) [11...35)  = PhiInst (:string|number) %8: number, %BB0, %33: string|number, %BB3
// CHINT-NEXT:           %36            = ReturnInst %35: string|number
// CHINT-NEXT:function_end

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "bench": string
// CHECK-NEXT:  {loc0}    %1 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {loc1}    %2 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %bench(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyStrictInst {loc1} %2: untypedFunction, {loc0} %1: object, "bench": string
// CHECK-NEXT:  {loc1}    %4 = TryLoadGlobalPropertyInst (:any) {loc0} %1: object, "print": string
// CHECK-NEXT:  {loc0}    %5 = LoadPropertyInst (:any) {loc0} %1: object, "bench": string
// CHECK-NEXT:  {np2}     %6 = LIRLoadConstInst (:number) 100: number
// CHECK-NEXT:  {np1}     %7 = LIRLoadConstInst (:number) 4000000: number
// CHECK-NEXT:  {np0}     %8 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {loc0}    %9 = CallInst (:any) {loc0} %5: any, empty: any, false: boolean, empty: any, {np0} %8: undefined, {np0} %8: undefined, {np1} %7: number, {np2} %6: number
// CHECK-NEXT:  {loc0}   %10 = CallInst (:any) {loc1} %4: any, empty: any, false: boolean, empty: any, {np0} %8: undefined, {np0} %8: undefined, {loc0} %9: any
// CHECK-NEXT:                 ReturnInst {loc0} %10: any
// CHECK-NEXT:function_end

// CHECK:function bench(lc: any, fc: any): string|number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {loc2}    %0 = LoadParamInst (:any) %fc: any
// CHECK-NEXT:  {loc0}    %1 = LoadParamInst (:any) %lc: any
// CHECK-NEXT:  {loc1}    %2 = UnaryDecInst (:number|bigint) {loc0} %1: any
// CHECK-NEXT:  {np2}     %3 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:  {np0}     %4 = BinaryGreaterThanOrEqualInst (:boolean) {loc1} %2: number|bigint, {np2} %3: number
// CHECK-NEXT:  {np1}     %5 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  {loc0}    %6 = MovInst (:number) {np2} %3: number
// CHECK-NEXT:  {loc1}    %7 = MovInst (:number|bigint) {loc1} %2: number|bigint
// CHECK-NEXT:  {loc0}    %8 = MovInst (:number) {loc0} %6: number
// CHECK-NEXT:                 CondBranchInst {np0} %4: boolean, %BB1, %BB4
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {loc0}   %10 = PhiInst (:string|number) {loc0} %6: number, %BB0, {loc0} %31: string|number, %BB3
// CHECK-NEXT:  {loc1}   %11 = PhiInst (:number|bigint) {loc1} %7: number|bigint, %BB0, {loc1} %32: number|bigint, %BB3
// CHECK-NEXT:  {loc4}   %12 = UnaryDecInst (:number|bigint) {loc2} %0: any
// CHECK-NEXT:  {np0}    %13 = BinaryGreaterThanInst (:boolean) {loc4} %12: number|bigint, {np1} %5: number
// CHECK-NEXT:  {loc3}   %14 = MovInst (:any) {loc2} %0: any
// CHECK-NEXT:  {loc4}   %15 = MovInst (:number|bigint) {loc4} %12: number|bigint
// CHECK-NEXT:  {loc3}   %16 = MovInst (:any) {loc3} %14: any
// CHECK-NEXT:                 CondBranchInst {np0} %13: boolean, %BB2, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {loc3}   %18 = PhiInst (:any) {loc3} %14: any, %BB1, {loc3} %23: number|bigint, %BB2
// CHECK-NEXT:  {loc4}   %19 = PhiInst (:number|bigint) {loc4} %15: number|bigint, %BB1, {loc4} %24: number|bigint, %BB2
// CHECK-NEXT:  {loc3}   %20 = BinaryMultiplyInst (:number|bigint) {loc3} %18: any, {loc4} %19: number|bigint
// CHECK-NEXT:  {loc4}   %21 = UnaryDecInst (:number|bigint) {loc4} %19: number|bigint
// CHECK-NEXT:  {np0}    %22 = BinaryGreaterThanInst (:boolean) {loc4} %21: number|bigint, {np1} %5: number
// CHECK-NEXT:  {loc3}   %23 = MovInst (:number|bigint) {loc3} %20: number|bigint
// CHECK-NEXT:  {loc4}   %24 = MovInst (:number|bigint) {loc4} %21: number|bigint
// CHECK-NEXT:  {loc3}   %25 = MovInst (:number|bigint) {loc3} %23: number|bigint
// CHECK-NEXT:                 CondBranchInst {np0} %22: boolean, %BB2, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {loc3}   %27 = PhiInst (:any) {loc3} %16: any, %BB1, {loc3} %25: number|bigint, %BB2
// CHECK-NEXT:  {loc0}   %28 = BinaryAddInst (:string|number) {loc0} %10: string|number, {loc3} %27: any
// CHECK-NEXT:  {loc1}   %29 = UnaryDecInst (:number|bigint) {loc1} %11: number|bigint
// CHECK-NEXT:  {np0}    %30 = BinaryGreaterThanOrEqualInst (:boolean) {loc1} %29: number|bigint, {np2} %3: number
// CHECK-NEXT:  {loc0}   %31 = MovInst (:string|number) {loc0} %28: string|number
// CHECK-NEXT:  {loc1}   %32 = MovInst (:number|bigint) {loc1} %29: number|bigint
// CHECK-NEXT:  {loc0}   %33 = MovInst (:string|number) {loc0} %31: string|number
// CHECK-NEXT:                 CondBranchInst {np0} %30: boolean, %BB1, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  {loc0}   %35 = PhiInst (:string|number) {loc0} %8: number, %BB0, {loc0} %33: string|number, %BB3
// CHECK-NEXT:                 ReturnInst {loc0} %35: string|number
// CHECK-NEXT:function_end
