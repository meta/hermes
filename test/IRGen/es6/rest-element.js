/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

function f1(t) {
    var [...a] = t;
}

function f2(t) {
    var [...[b, c]] = t;
}

function f3(t) {
    for(var[...d] in t);
}

function f4(t) {
    var a, b;
    [a, ...[b[0]]] = t;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "f1": string
// CHECK-NEXT:       DeclareGlobalVarInst "f2": string
// CHECK-NEXT:       DeclareGlobalVarInst "f3": string
// CHECK-NEXT:       DeclareGlobalVarInst "f4": string
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f1(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %5: untypedFunction, globalObject: object, "f1": string
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f2(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %7: untypedFunction, globalObject: object, "f2": string
// CHECK-NEXT:  %9 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f3(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %9: untypedFunction, globalObject: object, "f3": string
// CHECK-NEXT:  %11 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f4(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %11: untypedFunction, globalObject: object, "f4": string
// CHECK-NEXT:  %13 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:        StoreStackInst undefined: undefined, %13: any
// CHECK-NEXT:  %15 = LoadStackInst (:any) %13: any
// CHECK-NEXT:        ReturnInst %15: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [t: any, a: any]

// CHECK:function f1(t: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %t: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.t]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS1.a]: any
// CHECK-NEXT:  %5 = LoadFrameInst (:any) %1: environment, [%VS1.t]: any
// CHECK-NEXT:  %6 = AllocStackInst (:any) $?anon_0_iter: any
// CHECK-NEXT:  %7 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %5: any, %7: any
// CHECK-NEXT:  %9 = IteratorBeginInst (:any) %7: any
// CHECK-NEXT:        StoreStackInst %9: any, %6: any
// CHECK-NEXT:  %11 = AllocStackInst (:any) $?anon_2_iterValue: any
// CHECK-NEXT:  %12 = AllocStackInst (:any) $?anon_3_exc: any
// CHECK-NEXT:  %13 = AllocArrayInst (:object) 0: number
// CHECK-NEXT:  %14 = AllocStackInst (:number) $?anon_4_n: any
// CHECK-NEXT:        StoreStackInst 0: number, %14: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %17 = LoadStackInst (:any) %6: any
// CHECK-NEXT:  %18 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %19 = IteratorCloseInst (:any) %17: any, %18: any, true: boolean
// CHECK-NEXT:  %20 = LoadStackInst (:any) %12: any
// CHECK-NEXT:        ThrowInst %20: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %22 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %23 = IteratorNextInst (:any) %6: any, %22: any
// CHECK-NEXT:  %24 = LoadStackInst (:any) %6: any
// CHECK-NEXT:  %25 = BinaryStrictlyEqualInst (:any) %24: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %25: any, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %27 = LoadStackInst (:number) %14: number
// CHECK-NEXT:        TryStartInst %BB5, %BB7
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: object, [%VS1.a]: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %31 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %31: any, %12: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %34 = BinaryAddInst (:number) %27: number, 1: number
// CHECK-NEXT:        StoreStackInst %34: number, %14: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        DefineOwnPropertyInst %23: any, %13: object, %27: number, true: boolean
// CHECK-NEXT:        TryEndInst %BB5, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [t: any, b: any, c: any]

// CHECK:function f2(t: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %t: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS2.t]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS2.b]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS2.c]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %1: environment, [%VS2.t]: any
// CHECK-NEXT:  %7 = AllocStackInst (:any) $?anon_0_iter: any
// CHECK-NEXT:  %8 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %6: any, %8: any
// CHECK-NEXT:  %10 = IteratorBeginInst (:any) %8: any
// CHECK-NEXT:        StoreStackInst %10: any, %7: any
// CHECK-NEXT:  %12 = AllocStackInst (:any) $?anon_2_iterValue: any
// CHECK-NEXT:  %13 = AllocStackInst (:any) $?anon_3_exc: any
// CHECK-NEXT:        TryStartInst %BB5, %BB7
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %15 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %16 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %17 = IteratorCloseInst (:any) %15: any, %16: any, true: boolean
// CHECK-NEXT:  %18 = LoadStackInst (:any) %13: any
// CHECK-NEXT:        ThrowInst %18: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %20 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %21 = IteratorNextInst (:any) %7: any, %20: any
// CHECK-NEXT:  %22 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %23 = BinaryStrictlyEqualInst (:any) %22: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %23: any, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %25 = LoadStackInst (:number) %32: number
// CHECK-NEXT:        TryStartInst %BB9, %BB11
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        TryStartInst %BB13, %BB15
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %28 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %28: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %31 = AllocArrayInst (:object) 0: number
// CHECK-NEXT:  %32 = AllocStackInst (:number) $?anon_4_n: any
// CHECK-NEXT:        StoreStackInst 0: number, %32: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        TryEndInst %BB5, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %37 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %37: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %40 = BinaryAddInst (:number) %25: number, 1: number
// CHECK-NEXT:        StoreStackInst %40: number, %32: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        DefineOwnPropertyInst %21: any, %31: object, %25: number, true: boolean
// CHECK-NEXT:        TryEndInst %BB9, %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:        BranchInst %BB10
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %46 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %46: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB14:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %50 = AllocStackInst (:any) $?anon_5_iter: any
// CHECK-NEXT:  %51 = AllocStackInst (:any) $?anon_6_sourceOrNext: any
// CHECK-NEXT:        StoreStackInst %31: object, %51: any
// CHECK-NEXT:  %53 = IteratorBeginInst (:any) %51: any
// CHECK-NEXT:        StoreStackInst %53: any, %50: any
// CHECK-NEXT:  %55 = AllocStackInst (:any) $?anon_7_iterValue: any
// CHECK-NEXT:  %56 = LoadStackInst (:any) %51: any
// CHECK-NEXT:  %57 = IteratorNextInst (:any) %50: any, %56: any
// CHECK-NEXT:        StoreStackInst %57: any, %55: any
// CHECK-NEXT:  %59 = LoadStackInst (:any) %55: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %59: any, [%VS2.b]: any
// CHECK-NEXT:  %61 = LoadStackInst (:any) %51: any
// CHECK-NEXT:  %62 = IteratorNextInst (:any) %50: any, %61: any
// CHECK-NEXT:        StoreStackInst %62: any, %55: any
// CHECK-NEXT:  %64 = LoadStackInst (:any) %55: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %64: any, [%VS2.c]: any
// CHECK-NEXT:  %66 = LoadStackInst (:any) %50: any
// CHECK-NEXT:  %67 = LoadStackInst (:any) %51: any
// CHECK-NEXT:  %68 = IteratorCloseInst (:any) %66: any, %67: any, false: boolean
// CHECK-NEXT:        TryEndInst %BB13, %BB16
// CHECK-NEXT:%BB16:
// CHECK-NEXT:        BranchInst %BB14
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [t: any, d: any]

// CHECK:function f3(t: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %t: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS3.t]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS3.d]: any
// CHECK-NEXT:  %5 = AllocStackInst (:any) $?anon_0_iter: any
// CHECK-NEXT:  %6 = AllocStackInst (:any) $?anon_1_base: any
// CHECK-NEXT:  %7 = AllocStackInst (:number) $?anon_2_idx: any
// CHECK-NEXT:  %8 = AllocStackInst (:number) $?anon_3_size: any
// CHECK-NEXT:  %9 = LoadFrameInst (:any) %1: environment, [%VS3.t]: any
// CHECK-NEXT:        StoreStackInst %9: any, %6: any
// CHECK-NEXT:  %11 = AllocStackInst (:any) $?anon_4_prop: any
// CHECK-NEXT:        GetPNamesInst %5: any, %6: any, %7: number, %8: number, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        GetNextPNameInst %11: any, %6: any, %7: number, %8: number, %5: any, %BB1, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %15 = LoadStackInst (:any) %11: any
// CHECK-NEXT:  %16 = AllocStackInst (:any) $?anon_5_iter: any
// CHECK-NEXT:  %17 = AllocStackInst (:any) $?anon_6_sourceOrNext: any
// CHECK-NEXT:        StoreStackInst %15: any, %17: any
// CHECK-NEXT:  %19 = IteratorBeginInst (:any) %17: any
// CHECK-NEXT:        StoreStackInst %19: any, %16: any
// CHECK-NEXT:  %21 = AllocStackInst (:any) $?anon_7_iterValue: any
// CHECK-NEXT:  %22 = AllocStackInst (:any) $?anon_8_exc: any
// CHECK-NEXT:  %23 = AllocArrayInst (:object) 0: number
// CHECK-NEXT:  %24 = AllocStackInst (:number) $?anon_9_n: any
// CHECK-NEXT:        StoreStackInst 0: number, %24: number
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %27 = LoadStackInst (:any) %16: any
// CHECK-NEXT:  %28 = LoadStackInst (:any) %17: any
// CHECK-NEXT:  %29 = IteratorCloseInst (:any) %27: any, %28: any, true: boolean
// CHECK-NEXT:  %30 = LoadStackInst (:any) %22: any
// CHECK-NEXT:        ThrowInst %30: any
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %32 = LoadStackInst (:any) %17: any
// CHECK-NEXT:  %33 = IteratorNextInst (:any) %16: any, %32: any
// CHECK-NEXT:  %34 = LoadStackInst (:any) %16: any
// CHECK-NEXT:  %35 = BinaryStrictlyEqualInst (:any) %34: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %35: any, %BB7, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %37 = LoadStackInst (:number) %24: number
// CHECK-NEXT:        TryStartInst %BB8, %BB10
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        StoreFrameInst %1: environment, %23: object, [%VS3.d]: any
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %41 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %41: any, %22: any
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %44 = BinaryAddInst (:number) %37: number, 1: number
// CHECK-NEXT:        StoreStackInst %44: number, %24: number
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB10:
// CHECK-NEXT:        DefineOwnPropertyInst %33: any, %23: object, %37: number, true: boolean
// CHECK-NEXT:        TryEndInst %BB8, %BB11
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [t: any, a: any, b: any]

// CHECK:function f4(t: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %t: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS4.t]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS4.a]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS4.b]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %1: environment, [%VS4.t]: any
// CHECK-NEXT:  %7 = AllocStackInst (:any) $?anon_0_iter: any
// CHECK-NEXT:  %8 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHECK-NEXT:       StoreStackInst %6: any, %8: any
// CHECK-NEXT:  %10 = IteratorBeginInst (:any) %8: any
// CHECK-NEXT:        StoreStackInst %10: any, %7: any
// CHECK-NEXT:  %12 = AllocStackInst (:any) $?anon_2_iterValue: any
// CHECK-NEXT:  %13 = AllocStackInst (:any) $?anon_3_exc: any
// CHECK-NEXT:  %14 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %15 = IteratorNextInst (:any) %7: any, %14: any
// CHECK-NEXT:        StoreStackInst %15: any, %12: any
// CHECK-NEXT:  %17 = LoadStackInst (:any) %12: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %17: any, [%VS4.a]: any
// CHECK-NEXT:        TryStartInst %BB5, %BB7
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %20 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %21 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %22 = IteratorCloseInst (:any) %20: any, %21: any, true: boolean
// CHECK-NEXT:  %23 = LoadStackInst (:any) %13: any
// CHECK-NEXT:        ThrowInst %23: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %25 = LoadStackInst (:any) %8: any
// CHECK-NEXT:  %26 = IteratorNextInst (:any) %7: any, %25: any
// CHECK-NEXT:  %27 = LoadStackInst (:any) %7: any
// CHECK-NEXT:  %28 = BinaryStrictlyEqualInst (:any) %27: any, undefined: undefined
// CHECK-NEXT:        CondBranchInst %28: any, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %30 = LoadStackInst (:number) %37: number
// CHECK-NEXT:        TryStartInst %BB9, %BB11
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        TryStartInst %BB13, %BB15
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %33 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %33: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %36 = AllocArrayInst (:object) 0: number
// CHECK-NEXT:  %37 = AllocStackInst (:number) $?anon_4_n: any
// CHECK-NEXT:        StoreStackInst 0: number, %37: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        TryEndInst %BB5, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %42 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %42: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %45 = BinaryAddInst (:number) %30: number, 1: number
// CHECK-NEXT:        StoreStackInst %45: number, %37: number
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        DefineOwnPropertyInst %26: any, %36: object, %30: number, true: boolean
// CHECK-NEXT:        TryEndInst %BB9, %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:        BranchInst %BB10
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %51 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %51: any, %13: any
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:%BB14:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %55 = AllocStackInst (:any) $?anon_5_iter: any
// CHECK-NEXT:  %56 = AllocStackInst (:any) $?anon_6_sourceOrNext: any
// CHECK-NEXT:        StoreStackInst %36: object, %56: any
// CHECK-NEXT:  %58 = IteratorBeginInst (:any) %56: any
// CHECK-NEXT:        StoreStackInst %58: any, %55: any
// CHECK-NEXT:  %60 = AllocStackInst (:any) $?anon_7_iterValue: any
// CHECK-NEXT:  %61 = AllocStackInst (:any) $?anon_8_exc: any
// CHECK-NEXT:        TryStartInst %BB17, %BB19
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %63 = LoadStackInst (:any) %55: any
// CHECK-NEXT:  %64 = LoadStackInst (:any) %56: any
// CHECK-NEXT:  %65 = IteratorCloseInst (:any) %63: any, %64: any, true: boolean
// CHECK-NEXT:  %66 = LoadStackInst (:any) %61: any
// CHECK-NEXT:        ThrowInst %66: any, %BB13
// CHECK-NEXT:%BB17:
// CHECK-NEXT:  %68 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %68: any, %61: any
// CHECK-NEXT:        BranchInst %BB16
// CHECK-NEXT:%BB18:
// CHECK-NEXT:  %71 = LoadStackInst (:any) %56: any
// CHECK-NEXT:  %72 = IteratorNextInst (:any) %55: any, %71: any
// CHECK-NEXT:        StoreStackInst %72: any, %60: any
// CHECK-NEXT:        TryStartInst %BB21, %BB23
// CHECK-NEXT:%BB19:
// CHECK-NEXT:  %75 = LoadFrameInst (:any) %1: environment, [%VS4.b]: any
// CHECK-NEXT:        TryEndInst %BB17, %BB20
// CHECK-NEXT:%BB20:
// CHECK-NEXT:        BranchInst %BB18
// CHECK-NEXT:%BB21:
// CHECK-NEXT:  %78 = CatchInst (:any)
// CHECK-NEXT:        StoreStackInst %78: any, %61: any
// CHECK-NEXT:        BranchInst %BB16
// CHECK-NEXT:%BB22:
// CHECK-NEXT:  %81 = LoadStackInst (:any) %55: any
// CHECK-NEXT:  %82 = LoadStackInst (:any) %56: any
// CHECK-NEXT:  %83 = IteratorCloseInst (:any) %81: any, %82: any, false: boolean
// CHECK-NEXT:        TryEndInst %BB13, %BB25
// CHECK-NEXT:%BB23:
// CHECK-NEXT:  %85 = LoadStackInst (:any) %60: any
// CHECK-NEXT:        StorePropertyLooseInst %85: any, %75: any, 0: number
// CHECK-NEXT:        TryEndInst %BB21, %BB24
// CHECK-NEXT:%BB24:
// CHECK-NEXT:        BranchInst %BB22
// CHECK-NEXT:%BB25:
// CHECK-NEXT:        BranchInst %BB14
// CHECK-NEXT:function_end
