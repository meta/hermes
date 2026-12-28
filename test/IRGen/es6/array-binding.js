/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

var [a, [b = 1, c] = [,2]] = x;

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "a": string
// CHECK-NEXT:       DeclareGlobalVarInst "b": string
// CHECK-NEXT:       DeclareGlobalVarInst "c": string
// CHECK-NEXT:  %4 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %4: any
// CHECK-NEXT:  %6 = TryLoadGlobalPropertyInst (:any) globalObject: object, "x": string
// CHECK-NEXT:  %7 = AllocStackInst (:any) $?anon_1_iter: any
// CHECK-NEXT:  %8 = AllocStackInst (:any) $?anon_2_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %6: any, %8: any
// CHECK-NEXT:  %10 = IteratorBeginInst (:any) %8: any
// CHECK-NEXT:        StoreStackInst %10: any, %7: any
// CHECK-NEXT:  %12 = AllocStackInst (:any) $?anon_3_iterValue: any
// CHECK-NEXT:  %13 = AllocStackInst (:any) $?anon_4_exc: any
// CHECK-NEXT:        TryStartInst %BB2, %BB4
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %15 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %16 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %17 = IteratorCloseInst (:any) %15: any, %16: any, true: boolean
// CHECK-NEXT:  %18 = LoadStackInst (:any) %13: any
// CHECK-NEXT:        ThrowInst %18: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %20 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %20: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %23 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %24 = IteratorNextInst (:any) %7: any, %23: any
// CHECK-NEXT:        StoreStackInst %24: any, %12: any
// CHECK-NEXT:        TryStartInst %BB6, %BB8
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        TryEndInst %BB2, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %29 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %29: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %32 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %33 = IteratorNextInst (:any) %7: any, %32: any
// CHECK-NEXT:        StoreStackInst %33: any, %12: any
// CHECK-NEXT:  %35 = LoadStackInst (:any) %12: any
// CHECK-NEXT:  %36 = BinaryStrictlyNotEqualInst (:any) %35: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %36: any, %BB11, %BB10
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %38 = LoadStackInst (:any) %12: any
// CHECK-NEXT:        StorePropertyLooseInst %38: any, globalObject: object, "a": string
// CHECK-NEXT:        TryEndInst %BB6, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:%BB10:
// CHECK-NEXT:        TryStartInst %BB12, %BB14
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        TryStartInst %BB16, %BB18
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %44 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %44: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB13:
// CHECK-NEXT:        BranchInst %BB11
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %48 = AllocArrayInst (:object) 2: uint31
// CHECK-NEXT:        DefineOwnInDenseArrayInst 2: uint31, %48: object, 1: uint31
// CHECK-NEXT:        StoreStackInst %48: object, %12: any
// CHECK-NEXT:        TryEndInst %BB12, %BB15
// CHECK-NEXT:%BB15:
// CHECK-NEXT:        BranchInst %BB13
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %53 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %53: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB17:
// CHECK-NEXT:  %56 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %57 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %58 = IteratorCloseInst (:any) %56: any, %57: any, false: boolean
// CHECK-NEXT:  %59 = LoadStackInst (:any) %4: any
// CHECK-NEXT:        ReturnInst %59: any
// CHECK-NEXT:%BB18:
// CHECK-NEXT:  %61 = LoadStackInst (:any) %12: any
// CHECK-NEXT:  %62 = AllocStackInst (:any) $?anon_5_iter: any
// CHECK-NEXT:  %63 = AllocStackInst (:any) $?anon_6_sourceOrNext: any
// CHECK-NEXT:        StoreStackInst %61: any, %63: any
// CHECK-NEXT:  %65 = IteratorBeginInst (:any) %63: any
// CHECK-NEXT:        StoreStackInst %65: any, %62: any
// CHECK-NEXT:  %67 = AllocStackInst (:any) $?anon_7_iterValue: any
// CHECK-NEXT:  %68 = AllocStackInst (:any) $?anon_8_exc: any
// CHECK-NEXT:        TryStartInst %BB20, %BB22
// CHECK-NEXT:%BB19:
// CHECK-NEXT:  %70 = LoadStackInst (:any) %62: any
// CHECK-NEXT:  %71 = LoadStackInst (:any) %63: any
// CHECK-NEXT:  %72 = IteratorCloseInst (:any) %70: any, %71: any, true: boolean
// CHECK-NEXT:  %73 = LoadStackInst (:any) %68: any
// CHECK-NEXT:        ThrowInst %73: any, %BB16
// CHECK-NEXT:%BB20:
// CHECK-NEXT:  %75 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %75: any, %68: any
// CHECK-NEXT:        BranchInst %BB19
// CHECK-NEXT:%BB21:
// CHECK-NEXT:  %78 = LoadStackInst (:any) %63: any
// CHECK-NEXT:  %79 = IteratorNextInst (:any) %62: any, %78: any
// CHECK-NEXT:        StoreStackInst %79: any, %67: any
// CHECK-NEXT:  %81 = LoadStackInst (:any) %67: any
// CHECK-NEXT:  %82 = BinaryStrictlyNotEqualInst (:any) %81: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %82: any, %BB25, %BB24
// CHECK-NEXT:%BB22:
// CHECK-NEXT:        TryEndInst %BB20, %BB23
// CHECK-NEXT:%BB23:
// CHECK-NEXT:        BranchInst %BB21
// CHECK-NEXT:%BB24:
// CHECK-NEXT:        TryStartInst %BB26, %BB28
// CHECK-NEXT:%BB25:
// CHECK-NEXT:        TryStartInst %BB30, %BB32
// CHECK-NEXT:%BB26:
// CHECK-NEXT:  %88 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %88: any, %68: any
// CHECK-NEXT:        BranchInst %BB19
// CHECK-NEXT:%BB27:
// CHECK-NEXT:        BranchInst %BB25
// CHECK-NEXT:%BB28:
// CHECK-NEXT:        StoreStackInst 1: uint31, %67: any
// CHECK-NEXT:        TryEndInst %BB26, %BB29
// CHECK-NEXT:%BB29:
// CHECK-NEXT:        BranchInst %BB27
// CHECK-NEXT:%BB30:
// CHECK-NEXT:  %95 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %95: any, %68: any
// CHECK-NEXT:        BranchInst %BB19
// CHECK-NEXT:%BB31:
// CHECK-NEXT:  %98 = LoadStackInst (:any) %63: any
// CHECK-NEXT:  %99 = IteratorNextInst (:any) %62: any, %98: any
// CHECK-NEXT:         StoreStackInst %99: any, %67: any
// CHECK-NEXT:         TryStartInst %BB34, %BB36
// CHECK-NEXT:%BB32:
// CHECK-NEXT:  %102 = LoadStackInst (:any) %67: any
// CHECK-NEXT:         StorePropertyLooseInst %102: any, globalObject: object, "b": string
// CHECK-NEXT:         TryEndInst %BB30, %BB33
// CHECK-NEXT:%BB33:
// CHECK-NEXT:         BranchInst %BB31
// CHECK-NEXT:%BB34:
// CHECK-NEXT:  %106 = CatchInst (:any)
// CHECK-NEXT:         StoreStackInst %106: any, %68: any
// CHECK-NEXT:         BranchInst %BB19
// CHECK-NEXT:%BB35:
// CHECK-NEXT:  %109 = LoadStackInst (:any) %62: any
// CHECK-NEXT:  %110 = LoadStackInst (:any) %63: any
// CHECK-NEXT:  %111 = IteratorCloseInst (:any) %109: any, %110: any, false: boolean
// CHECK-NEXT:         TryEndInst %BB16, %BB38
// CHECK-NEXT:%BB36:
// CHECK-NEXT:  %113 = LoadStackInst (:any) %67: any
// CHECK-NEXT:         StorePropertyLooseInst %113: any, globalObject: object, "c": string
// CHECK-NEXT:         TryEndInst %BB34, %BB37
// CHECK-NEXT:%BB37:
// CHECK-NEXT:         BranchInst %BB35
// CHECK-NEXT:%BB38:
// CHECK-NEXT:         BranchInst %BB17
// CHECK-NEXT:function_end
