/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Where an expression selects one of several values, all of them have the form
// that the whole expression has.

'use strict';

(function () {

function conditional(c: boolean, i: i32, u: u32): void {
  let a = c ? u : 5;
  let b = c ? u : 'none';
  let d = c ? u : (c ? 5 : 's');
  // The bits do not say which of the two types it was.
  let e = c ? i : u;
  let f = ((c ? i : u): u32);
  let g: u32 = c ? 1 : 0;
}

// A union is tested for null in its raw form, and is no union after that.
function logical(x: ?u32, i: i32, s: string): void {
  let a = x ?? 7;
  let b = i ?? 7;
  let c = x || i;
  let d = x || 7;
  let e = x && s;
  let f = i && s;
  let g = null ?? i;
  let h: ?i32 = (i || 0) ?? 5;
}

function logicalAssignment(x: ?u32, i: i32, o: {x: ?u32}): void {
  let a = x ??= 7;
  let b = x ||= 7;
  let c = x &&= null;
  let d = i ||= 5;
  let e = o.x ??= 7;
}

function sequence(c: boolean, i: i32, u: u32): void {
  let a = (c, i);
  let b: ?i32 = (u, c ? 5 : null);
}

// An integer is compared with 0, and a union as a JavaScript value.
function conditions(i: i32, x: ?u32): void {
  if (i) print();
  while (!i) print();
  if (x) print();
  if (x ?? i) print();
  if (i || x) print();
}

function typeOf(i: i32, x: ?u32, o: {x: ?u32}): void {
  let a = typeof i;
  let b = typeof (x ?? 's');
  let c = typeof x;
  let d = typeof o.x;
}

});

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %1: any
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:  %4 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %5 = UnionNarrowTrustedInst (:exactObject()) %4: object
// CHECK-NEXT:  %6 = CallInst [njsf] (:any) %3: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: exactObject()
// CHECK-NEXT:       StoreStackInst %6: any, %1: any
// CHECK-NEXT:  %8 = LoadStackInst (:any) %1: any
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [exports: any]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %1: environment, %VS1: any, %" 1#"(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [conditional: function((boolean, int32, uint32) => undefined), logical: function((undefined|null|uint32=, int32, string) => undefined), logicalAssignment: function((undefined|null|uint32=, int32, exactObject(x: undefined|null|uint32)) => undefined), sequence: function((boolean, int32, uint32) => undefined), conditions: function((int32, undefined|null|uint32=) => undefined), typeOf: function((int32, undefined|null|uint32=, exactObject(x: undefined|null|uint32)) => undefined)]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = CreateFunctionInst (:function((boolean, int32, uint32) => undefined)) %1: environment, %VS2: any, %conditional(): functionCode((boolean, int32, uint32) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: function((boolean, int32, uint32) => undefined), [%VS2.conditional]: function((boolean, int32, uint32) => undefined)
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((undefined|null|uint32=, int32, string) => undefined)) %1: environment, %VS2: any, %logical(): functionCode((undefined|null|uint32=, int32, string) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function((undefined|null|uint32=, int32, string) => undefined), [%VS2.logical]: function((undefined|null|uint32=, int32, string) => undefined)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((undefined|null|uint32=, int32, exactObject(x: undefined|null|uint32)) => undefined)) %1: environment, %VS2: any, %logicalAssignment(): functionCode((undefined|null|uint32=, int32, exactObject(x: undefined|null|uint32)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((undefined|null|uint32=, int32, exactObject(x: undefined|null|uint32)) => undefined), [%VS2.logicalAssignment]: function((undefined|null|uint32=, int32, exactObject(x: undefined|null|uint32)) => undefined)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((boolean, int32, uint32) => undefined)) %1: environment, %VS2: any, %sequence(): functionCode((boolean, int32, uint32) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: function((boolean, int32, uint32) => undefined), [%VS2.sequence]: function((boolean, int32, uint32) => undefined)
// CHECK-NEXT:  %10 = CreateFunctionInst (:function((int32, undefined|null|uint32=) => undefined)) %1: environment, %VS2: any, %conditions(): functionCode((int32, undefined|null|uint32=) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: function((int32, undefined|null|uint32=) => undefined), [%VS2.conditions]: function((int32, undefined|null|uint32=) => undefined)
// CHECK-NEXT:  %12 = CreateFunctionInst (:function((int32, undefined|null|uint32=, exactObject(x: undefined|null|uint32)) => undefined)) %1: environment, %VS2: any, %typeOf(): functionCode((int32, undefined|null|uint32=, exactObject(x: undefined|null|uint32)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: function((int32, undefined|null|uint32=, exactObject(x: undefined|null|uint32)) => undefined), [%VS2.typeOf]: function((int32, undefined|null|uint32=, exactObject(x: undefined|null|uint32)) => undefined)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [c: boolean, i: bits32, u: bits32, a: bits32, b: string|bits32, d: string|bits32, e: number, f: bits32, g: bits32]

// CHECK:function conditional(c: boolean, i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: boolean, [%VS3.c]: boolean
// CHECK-NEXT:  %4 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %7 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: bits32, [%VS3.u]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.a]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS3.b]: string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS3.d]: string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS3.e]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.f]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.g]: bits32
// CHECK-NEXT:  %16 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %19 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %21 = PhiInst (:bits32) %19: bits32, %BB2, 5: bits32, %BB1
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: bits32, [%VS3.a]: bits32
// CHECK-NEXT:  %23 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %23: boolean, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %26 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %28 = PhiInst (:string|bits32) %26: bits32, %BB5, "none": string, %BB4
// CHECK-NEXT:        StoreFrameInst %1: environment, %28: string|bits32, [%VS3.b]: string|bits32
// CHECK-NEXT:  %30 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %30: boolean, %BB8, %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %32 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %32: boolean, %BB11, %BB10
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %36 = PhiInst (:string|bits32) %34: bits32, %BB8, %42: string|bits32, %BB12
// CHECK-NEXT:        StoreFrameInst %1: environment, %36: string|bits32, [%VS3.d]: string|bits32
// CHECK-NEXT:  %38 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %38: boolean, %BB14, %BB13
// CHECK-NEXT:%BB10:
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %42 = PhiInst (:string|bits32) 5: bits32, %BB11, "s": string, %BB10
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %44 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %45 = UBitsToNumberInst (:uint32) %44: bits32
// CHECK-NEXT:        BranchInst %BB15
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %47 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %48 = SBitsToNumberInst (:int32) %47: bits32
// CHECK-NEXT:        BranchInst %BB15
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %50 = PhiInst (:int32|uint32) %48: int32, %BB14, %45: uint32, %BB13
// CHECK-NEXT:        StoreFrameInst %1: environment, %50: int32|uint32, [%VS3.e]: number
// CHECK-NEXT:  %52 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %52: boolean, %BB17, %BB16
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %54 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %55 = UBitsToNumberInst (:uint32) %54: bits32
// CHECK-NEXT:        BranchInst %BB18
// CHECK-NEXT:%BB17:
// CHECK-NEXT:  %57 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %58 = SBitsToNumberInst (:int32) %57: bits32
// CHECK-NEXT:        BranchInst %BB18
// CHECK-NEXT:%BB18:
// CHECK-NEXT:  %60 = PhiInst (:int32|uint32) %58: int32, %BB17, %55: uint32, %BB16
// CHECK-NEXT:  %61 = NumberToBitsInst (:bits32) %60: int32|uint32
// CHECK-NEXT:  %62 = UBitsToNumberInst (:uint32) %61: bits32
// CHECK-NEXT:  %63 = FNotEqualInst (:boolean) %62: uint32, %60: int32|uint32
// CHECK-NEXT:        CondBranchInst %63: boolean, %BB19, %BB20
// CHECK-NEXT:%BB19:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB20:
// CHECK-NEXT:        StoreFrameInst %1: environment, %61: bits32, [%VS3.f]: bits32
// CHECK-NEXT:  %67 = LoadFrameInst (:boolean) %1: environment, [%VS3.c]: boolean
// CHECK-NEXT:        CondBranchInst %67: boolean, %BB22, %BB21
// CHECK-NEXT:%BB21:
// CHECK-NEXT:        BranchInst %BB23
// CHECK-NEXT:%BB22:
// CHECK-NEXT:        BranchInst %BB23
// CHECK-NEXT:%BB23:
// CHECK-NEXT:  %71 = PhiInst (:bits32) 1: bits32, %BB22, 0: bits32, %BB21
// CHECK-NEXT:        StoreFrameInst %1: environment, %71: bits32, [%VS3.g]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [x: undefined|null|bits32, i: bits32, s: string, a: bits32, b: bits32, c: number, d: bits32, e: undefined|null|string|bits32, f: string|bits32, g: bits32, h: undefined|null|bits32]

// CHECK:function logical(x: undefined|null|uint32, i: int32, s: string): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:undefined|null|bits32) %2: undefined|null|uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: undefined|null|bits32, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:string) %s: string
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: string, [%VS4.s]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.a]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.b]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS4.c]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.d]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS4.e]: undefined|null|string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS4.f]: string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS4.g]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS4.h]: undefined|null|bits32
// CHECK-NEXT:  %18 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %19 = BinaryEqualInst (:boolean) %18: undefined|null|bits32, null: null
// CHECK-NEXT:        CondBranchInst %19: boolean, %BB1, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %22 = PhiInst (:bits32) %27: bits32, %BB3, 7: bits32, %BB1
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: bits32, [%VS4.a]: bits32
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %25 = BinaryEqualInst (:boolean) %24: bits32, null: null
// CHECK-NEXT:        CondBranchInst %25: boolean, %BB4, %BB5
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %27 = UnionNarrowTrustedInst (:bits32) %18: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %30 = PhiInst (:bits32) %24: bits32, %BB2, 7: bits32, %BB4
// CHECK-NEXT:        StoreFrameInst %1: environment, %30: bits32, [%VS4.b]: bits32
// CHECK-NEXT:  %32 = AllocStackInst (:any) $?anon_0_logical: any
// CHECK-NEXT:  %33 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %34 = UBitsToNumberInst (:undefined|null|uint32) %33: undefined|null|bits32
// CHECK-NEXT:        StoreStackInst %34: undefined|null|uint32, %32: any
// CHECK-NEXT:        CondBranchInst %34: undefined|null|uint32, %BB7, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %37 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %38 = SBitsToNumberInst (:int32) %37: bits32
// CHECK-NEXT:        StoreStackInst %38: int32, %32: any
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %41 = LoadStackInst (:any) %32: any
// CHECK-NEXT:  %42 = CheckedTypeCastInst (:number) %41: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %42: number, [%VS4.c]: number
// CHECK-NEXT:  %44 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %45 = UBitsToNumberInst (:undefined|null|uint32) %44: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %45: undefined|null|uint32, %BB10, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %48 = PhiInst (:bits32) %53: bits32, %BB10, 7: bits32, %BB8
// CHECK-NEXT:        StoreFrameInst %1: environment, %48: bits32, [%VS4.d]: bits32
// CHECK-NEXT:  %50 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %51 = UBitsToNumberInst (:undefined|null|uint32) %50: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %51: undefined|null|uint32, %BB11, %BB12
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %53 = UnionNarrowTrustedInst (:bits32) %44: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  %55 = LoadFrameInst (:string) %1: environment, [%VS4.s]: string
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %57 = PhiInst (:undefined|null|string|bits32) %50: undefined|null|bits32, %BB9, %55: string, %BB11
// CHECK-NEXT:        StoreFrameInst %1: environment, %57: undefined|null|string|bits32, [%VS4.e]: undefined|null|string|bits32
// CHECK-NEXT:  %59 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %60 = BNeqInst (:boolean) %59: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %60: boolean, %BB13, %BB14
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %62 = LoadFrameInst (:string) %1: environment, [%VS4.s]: string
// CHECK-NEXT:        BranchInst %BB14
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %64 = PhiInst (:string|bits32) %59: bits32, %BB12, %62: string, %BB13
// CHECK-NEXT:        StoreFrameInst %1: environment, %64: string|bits32, [%VS4.f]: string|bits32
// CHECK-NEXT:        BranchInst %BB15
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %67 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:        BranchInst %BB16
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %69 = PhiInst (:bits32) %67: bits32, %BB15
// CHECK-NEXT:        StoreFrameInst %1: environment, %69: bits32, [%VS4.g]: bits32
// CHECK-NEXT:  %71 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %72 = BNeqInst (:boolean) %71: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %72: boolean, %BB18, %BB17
// CHECK-NEXT:%BB17:
// CHECK-NEXT:        BranchInst %BB18
// CHECK-NEXT:%BB18:
// CHECK-NEXT:  %75 = PhiInst (:bits32) %71: bits32, %BB16, 0: bits32, %BB17
// CHECK-NEXT:  %76 = BinaryEqualInst (:boolean) %75: bits32, null: null
// CHECK-NEXT:        CondBranchInst %76: boolean, %BB19, %BB20
// CHECK-NEXT:%BB19:
// CHECK-NEXT:        BranchInst %BB20
// CHECK-NEXT:%BB20:
// CHECK-NEXT:  %79 = PhiInst (:bits32) %75: bits32, %BB18, 5: bits32, %BB19
// CHECK-NEXT:        StoreFrameInst %1: environment, %79: bits32, [%VS4.h]: undefined|null|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [x: undefined|null|bits32, i: bits32, o: exactObject(x: undefined|null|uint32), a: bits32, b: bits32, c: undefined|null|bits32, d: bits32, e: bits32]

// CHECK:function logicalAssignment(x: undefined|null|uint32, i: int32, o: exactObject(x: undefined|null|uint32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:undefined|null|bits32) %2: undefined|null|uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: undefined|null|bits32, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS5.i]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:exactObject(x: undefined|null|uint32)) %o: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: exactObject(x: undefined|null|uint32), [%VS5.o]: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS5.a]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS5.b]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS5.c]: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS5.d]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS5.e]: bits32
// CHECK-NEXT:  %15 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %16 = BinaryEqualInst (:boolean) %15: undefined|null|bits32, null: null
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB1, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        StoreFrameInst %1: environment, 7: bits32, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %20 = PhiInst (:bits32) %25: bits32, %BB3, 7: bits32, %BB1
// CHECK-NEXT:        StoreFrameInst %1: environment, %20: bits32, [%VS5.a]: bits32
// CHECK-NEXT:  %22 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %23 = UBitsToNumberInst (:undefined|null|uint32) %22: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %23: undefined|null|uint32, %BB6, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %25 = UnionNarrowTrustedInst (:bits32) %15: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        StoreFrameInst %1: environment, 7: bits32, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %29 = PhiInst (:bits32) %34: bits32, %BB6, 7: bits32, %BB4
// CHECK-NEXT:        StoreFrameInst %1: environment, %29: bits32, [%VS5.b]: bits32
// CHECK-NEXT:  %31 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %32 = UBitsToNumberInst (:undefined|null|uint32) %31: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %32: undefined|null|uint32, %BB7, %BB8
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %34 = UnionNarrowTrustedInst (:bits32) %22: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        StoreFrameInst %1: environment, null: null, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %38 = PhiInst (:undefined|null|bits32) %31: undefined|null|bits32, %BB5, null: null, %BB7
// CHECK-NEXT:        StoreFrameInst %1: environment, %38: undefined|null|bits32, [%VS5.c]: undefined|null|bits32
// CHECK-NEXT:  %40 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %41 = BNeqInst (:boolean) %40: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %41: boolean, %BB10, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        StoreFrameInst %1: environment, 5: bits32, [%VS5.i]: bits32
// CHECK-NEXT:        BranchInst %BB10
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %45 = PhiInst (:bits32) %40: bits32, %BB8, 5: bits32, %BB9
// CHECK-NEXT:        StoreFrameInst %1: environment, %45: bits32, [%VS5.d]: bits32
// CHECK-NEXT:  %47 = LoadFrameInst (:exactObject(x: undefined|null|uint32)) %1: environment, [%VS5.o]: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:  %48 = PrLoadInst (:undefined|null|uint32) %47: exactObject(x: undefined|null|uint32), 0: uint31, "x": string
// CHECK-NEXT:  %49 = NumberToBitsInst (:undefined|null|bits32) %48: undefined|null|uint32
// CHECK-NEXT:  %50 = BinaryEqualInst (:boolean) %49: undefined|null|bits32, null: null
// CHECK-NEXT:        CondBranchInst %50: boolean, %BB11, %BB13
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        PrStoreInst 7: uint31, %47: exactObject(x: undefined|null|uint32), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %54 = PhiInst (:bits32) %57: bits32, %BB13, 7: bits32, %BB11
// CHECK-NEXT:        StoreFrameInst %1: environment, %54: bits32, [%VS5.e]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %57 = UnionNarrowTrustedInst (:bits32) %49: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [c: boolean, i: bits32, u: bits32, a: bits32, b: undefined|null|bits32]

// CHECK:function sequence(c: boolean, i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: boolean, [%VS6.c]: boolean
// CHECK-NEXT:  %4 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: bits32, [%VS6.i]: bits32
// CHECK-NEXT:  %7 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: bits32, [%VS6.u]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS6.a]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS6.b]: undefined|null|bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:boolean) %1: environment, [%VS6.c]: boolean
// CHECK-NEXT:  %13 = LoadFrameInst (:bits32) %1: environment, [%VS6.i]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: bits32, [%VS6.a]: bits32
// CHECK-NEXT:  %15 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %16 = LoadFrameInst (:boolean) %1: environment, [%VS6.c]: boolean
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %20 = PhiInst (:null|bits32) 5: bits32, %BB2, null: null, %BB1
// CHECK-NEXT:        StoreFrameInst %1: environment, %20: null|bits32, [%VS6.b]: undefined|null|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [i: bits32, x: undefined|null|bits32]

// CHECK:function conditions(i: int32, x: undefined|null|uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS7.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:undefined|null|bits32) %5: undefined|null|uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: undefined|null|bits32, [%VS7.x]: undefined|null|bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %9 = BNeqInst (:boolean) %8: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %9: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %11 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %12 = CallInst (:any) %11: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %15 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %16 = BNeqInst (:boolean) %15: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %18 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %19 = CallInst (:any) %18: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %21 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS7.x]: undefined|null|bits32
// CHECK-NEXT:  %22 = UBitsToNumberInst (:undefined|null|uint32) %21: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %22: undefined|null|uint32, %BB7, %BB8
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %25 = BNeqInst (:boolean) %24: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %25: boolean, %BB5, %BB4
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %27 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %28 = CallInst (:any) %27: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %31 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS7.x]: undefined|null|bits32
// CHECK-NEXT:  %32 = BinaryEqualInst (:any) %31: undefined|null|bits32, null: null
// CHECK-NEXT:        CondBranchInst %32: any, %BB13, %BB14
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %34 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %35 = CallInst (:any) %34: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB11:
// CHECK-NEXT:        BranchInst %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %38 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %39 = BNeqInst (:boolean) %38: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %39: boolean, %BB15, %BB18
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %41 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %42 = BNeqInst (:boolean) %41: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %42: boolean, %BB10, %BB11
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %44 = UBitsToNumberInst (:undefined|null|uint32) %31: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %44: undefined|null|uint32, %BB10, %BB11
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %46 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %47 = CallInst (:any) %46: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        BranchInst %BB17
// CHECK-NEXT:%BB16:
// CHECK-NEXT:        BranchInst %BB17
// CHECK-NEXT:%BB17:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB18:
// CHECK-NEXT:  %51 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS7.x]: undefined|null|bits32
// CHECK-NEXT:  %52 = UBitsToNumberInst (:undefined|null|uint32) %51: undefined|null|bits32
// CHECK-NEXT:        CondBranchInst %52: undefined|null|uint32, %BB15, %BB16
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [i: bits32, x: undefined|null|bits32, o: exactObject(x: undefined|null|uint32), a: string, b: string, c: string, d: string]

// CHECK:function typeOf(i: int32, x: undefined|null|uint32, o: exactObject(x: undefined|null|uint32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS8.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:undefined|null|bits32) %5: undefined|null|uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: undefined|null|bits32, [%VS8.x]: undefined|null|bits32
// CHECK-NEXT:  %8 = LoadParamInst (:exactObject(x: undefined|null|uint32)) %o: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: exactObject(x: undefined|null|uint32), [%VS8.o]: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS8.a]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS8.b]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS8.c]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS8.d]: string
// CHECK-NEXT:  %14 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %15 = TypeOfInst (:string) %14: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: string, [%VS8.a]: string
// CHECK-NEXT:  %17 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS8.x]: undefined|null|bits32
// CHECK-NEXT:  %18 = BinaryEqualInst (:boolean) %17: undefined|null|bits32, null: null
// CHECK-NEXT:        CondBranchInst %18: boolean, %BB1, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %21 = PhiInst (:string|bits32) %32: bits32, %BB3, "s": string, %BB1
// CHECK-NEXT:  %22 = TypeOfInst (:string) %21: string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: string, [%VS8.b]: string
// CHECK-NEXT:  %24 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS8.x]: undefined|null|bits32
// CHECK-NEXT:  %25 = TypeOfInst (:string) %24: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: string, [%VS8.c]: string
// CHECK-NEXT:  %27 = LoadFrameInst (:exactObject(x: undefined|null|uint32)) %1: environment, [%VS8.o]: exactObject(x: undefined|null|uint32)
// CHECK-NEXT:  %28 = PrLoadInst (:undefined|null|uint32) %27: exactObject(x: undefined|null|uint32), 0: uint31, "x": string
// CHECK-NEXT:  %29 = TypeOfInst (:string) %28: undefined|null|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %29: string, [%VS8.d]: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %32 = UnionNarrowTrustedInst (:bits32) %17: undefined|null|bits32
// CHECK-NEXT:        BranchInst %BB2
// CHECK-NEXT:function_end
