/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -Xcheck-integer-overflow=0 -Xdump-functions=arithmetic,otherArithmetic,update,compound,comparisons,otherComparisons,bits,bitsOfAny,index -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Operators on i32 and u32 compute on raw integers, if their operands and their
// result are integers, and on numbers otherwise. This is without checks for
// overflow, see integer-overflow-checks.js for these.

'use strict';

(function () {

const P = 31;

function arithmetic(i: i32, j: i32, u: u32, v: u32, c: boolean): void {
  let x1 = i + j;
  let x2 = u - v;
  let x3 = i * P;
  let x4 = -i;
  let x5 = i + (c ? 1 : 0);
  let x6 = u % 7;
  let x7 = u % 4294967295;
  let x8 = u % (i++, 7);
}

function otherArithmetic(
  i: i32,
  j: i32,
  u: u32,
  n: number,
  a: any,
  s: string,
): void {
  // Each operation in the chain has its own type.
  let x1 = i + j - n;
  let x2 = i + 1 - j + u;
  let x3 = u * i;
  let x4 = -u;
  let x5 = i % 7;
  let x6 = +i;
  let x7 = i / 2;
  let x8 = i + a;
  // The type is string, so this is not an operation on integers.
  let x9 = a ? u : s + 's';
}

function update(i: i32, u: u32, o: {x: u32}): void {
  let x1 = i++;
  let x2 = --u;
  let x3 = o.x++;
  let x4: number = ++o.x;
}

function compound(i: i32, j: i32, u: u32, n: number, a: any, o: {x: i32}): void {
  i += j;
  o.x -= i;
  u *= 3;
  u %= 10;
  // The result is cast to an i32.
  i += a;
  n += i;
}

function comparisons(i: i32, j: i32, u: u32, v: u32): void {
  let x1 = i < j;
  let x2 = i <= 5;
  let x3 = -5 > i;
  let x4 = i >= j;
  let x5 = u < v;
  let x6 = u <= 5;
  let x7 = 4294967295 > u;
  let x8 = u >= v;
  let x9 = i === j;
  let x10 = 5 !== u;
}

function otherComparisons(i: i32, u: u32, n: number, x: ?u32): void {
  let x1 = i < u;
  let x2 = i === u;
  let x3 = i < n;
  let x4 = u > -1;
  // A union is compared with null and undefined in its raw form.
  let x5 = x === null;
  let x6 = undefined !== x;
  let x7 = x == null;
  let x8 = x === u;
}

function bits(i: i32, u: u32, n: number): void {
  let x1 = i | u;
  let x2 = i ^ n;
  let x3 = u & 255;
  let x4 = i << 2;
  let x5 = u >> 1;
  let x6 = i >>> 0;
  let x7 = ~u;
  let x8: i32 = n >>> 1;
  let x9 = n | 0;
  u &= 15;
  n |= i;
}

// An operand of type any can be a BigInt, or an object with a valueOf method.
function bitsOfAny(i: i32, a: any): void {
  let x1: i32 = a | i;
  let x2: u32 = a >>> 1;
  let x3 = a & i;
  i ^= a;
  a <<= i;
}

function index(a: i32[], i: i32, u: u32, n: number, s: string): void {
  let x1 = a[i];
  a[u] = i;
  a[i + 1] += i;
  let x2 = a[5];
  let x3 = a[n];
  let x4 = s[i];
}

arithmetic(1, 2, 3, 4, true);
otherArithmetic(1, 2, 3, 4, 5, 's');
update(1, 2, {x: 3});
compound(1, 2, 3, 4, 5, {x: 6});
comparisons(1, 2, 3, 4);
otherComparisons(1, 2, 3, 4);
bits(1, 2, 3);
bitsOfAny(1, 2);
index([1], 0, 0, 0, 's');
});

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [P: number, arithmetic: function((int32, int32, uint32, uint32, boolean) => undefined), otherArithmetic: function((int32, int32, uint32, number, any=, string) => undefined), update: function((int32, uint32, exactObject(x: uint32)) => undefined), compound: function((int32, int32, uint32, number, any=, exactObject(x: int32)) => undefined), comparisons: function((int32, int32, uint32, uint32) => undefined), otherComparisons: function((int32, uint32, number, undefined|null|uint32=) => undefined), bits: function((int32, uint32, number) => undefined), bitsOfAny: function((int32, any=) => undefined), index: function((array(int32), int32, uint32, number, string) => undefined)]

// CHECK:scope %VS1 [i: bits32, j: bits32, u: bits32, v: bits32, c: boolean, x1: bits32, x2: bits32, x3: bits32, x4: bits32, x5: bits32, x6: bits32, x7: bits32, x8: bits32]

// CHECK:function arithmetic(i: int32, j: int32, u: uint32, v: uint32, c: boolean): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS1.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %j: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS1.j]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS1.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:uint32) %v: uint32
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS1.v]: bits32
// CHECK-NEXT:  %14 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: boolean, [%VS1.c]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x4]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x5]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x6]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x7]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS1.x8]: bits32
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS1.i]: bits32
// CHECK-NEXT:  %25 = LoadFrameInst (:bits32) %1: environment, [%VS1.j]: bits32
// CHECK-NEXT:  %26 = BAddInst (:bits32) %24: bits32, %25: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: bits32, [%VS1.x1]: bits32
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS1.u]: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS1.v]: bits32
// CHECK-NEXT:  %30 = BSubInst (:bits32) %28: bits32, %29: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %30: bits32, [%VS1.x2]: bits32
// CHECK-NEXT:  %32 = LoadFrameInst (:bits32) %1: environment, [%VS1.i]: bits32
// CHECK-NEXT:  %33 = LoadFrameInst (:number) %0: environment, [%VS0.P]: number
// CHECK-NEXT:  %34 = NumberToBitsInst (:bits32) %33: number
// CHECK-NEXT:  %35 = SBitsToNumberInst (:int32) %34: bits32
// CHECK-NEXT:  %36 = FNotEqualInst (:boolean) %35: int32, %33: number
// CHECK-NEXT:        CondBranchInst %36: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %39 = BMulInst (:bits32) %32: bits32, %34: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %39: bits32, [%VS1.x3]: bits32
// CHECK-NEXT:  %41 = LoadFrameInst (:bits32) %1: environment, [%VS1.i]: bits32
// CHECK-NEXT:  %42 = BSubInst (:bits32) 0: bits32, %41: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %42: bits32, [%VS1.x4]: bits32
// CHECK-NEXT:  %44 = LoadFrameInst (:bits32) %1: environment, [%VS1.i]: bits32
// CHECK-NEXT:  %45 = LoadFrameInst (:boolean) %1: environment, [%VS1.c]: boolean
// CHECK-NEXT:        CondBranchInst %45: boolean, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %49 = PhiInst (:bits32) 1: bits32, %BB4, 0: bits32, %BB3
// CHECK-NEXT:  %50 = BAddInst (:bits32) %44: bits32, %49: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %50: bits32, [%VS1.x5]: bits32
// CHECK-NEXT:  %52 = LoadFrameInst (:bits32) %1: environment, [%VS1.u]: bits32
// CHECK-NEXT:  %53 = UModInst (:bits32) %52: bits32, 7: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %53: bits32, [%VS1.x6]: bits32
// CHECK-NEXT:  %55 = LoadFrameInst (:bits32) %1: environment, [%VS1.u]: bits32
// CHECK-NEXT:  %56 = UModInst (:bits32) %55: bits32, -1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %56: bits32, [%VS1.x7]: bits32
// CHECK-NEXT:  %58 = LoadFrameInst (:bits32) %1: environment, [%VS1.u]: bits32
// CHECK-NEXT:  %59 = LoadFrameInst (:bits32) %1: environment, [%VS1.i]: bits32
// CHECK-NEXT:  %60 = BAddInst (:bits32) %59: bits32, 1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %60: bits32, [%VS1.i]: bits32
// CHECK-NEXT:  %62 = UModInst (:bits32) %58: bits32, 7: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %62: bits32, [%VS1.x8]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [i: bits32, j: bits32, u: bits32, n: number, a: any, s: string, x1: number, x2: number, x3: number, x4: number, x5: number, x6: number, x7: number, x8: any, x9: string|bits32]

// CHECK:function otherArithmetic(i: int32, j: int32, u: uint32, n: number, a: any, s: string): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS2.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %j: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS2.j]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS2.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:number) %n: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: number, [%VS2.n]: number
// CHECK-NEXT:  %13 = LoadParamInst (:any) %a: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: any, [%VS2.a]: any
// CHECK-NEXT:  %15 = LoadParamInst (:string) %s: string
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: string, [%VS2.s]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x1]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x2]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x3]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x4]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x5]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x6]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS2.x7]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS2.x8]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS2.x9]: string|bits32
// CHECK-NEXT:  %26 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %27 = LoadFrameInst (:bits32) %1: environment, [%VS2.j]: bits32
// CHECK-NEXT:  %28 = BAddInst (:bits32) %26: bits32, %27: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:number) %1: environment, [%VS2.n]: number
// CHECK-NEXT:  %30 = SBitsToNumberInst (:int32) %28: bits32
// CHECK-NEXT:  %31 = BinarySubtractInst (:any) %30: int32, %29: number
// CHECK-NEXT:  %32 = CheckedTypeCastInst (:number) %31: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %32: number, [%VS2.x1]: number
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %35 = BAddInst (:bits32) %34: bits32, 1: bits32
// CHECK-NEXT:  %36 = LoadFrameInst (:bits32) %1: environment, [%VS2.j]: bits32
// CHECK-NEXT:  %37 = BSubInst (:bits32) %35: bits32, %36: bits32
// CHECK-NEXT:  %38 = LoadFrameInst (:bits32) %1: environment, [%VS2.u]: bits32
// CHECK-NEXT:  %39 = SBitsToNumberInst (:int32) %37: bits32
// CHECK-NEXT:  %40 = UBitsToNumberInst (:uint32) %38: bits32
// CHECK-NEXT:  %41 = BinaryAddInst (:any) %39: int32, %40: uint32
// CHECK-NEXT:  %42 = CheckedTypeCastInst (:number) %41: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %42: number, [%VS2.x2]: number
// CHECK-NEXT:  %44 = LoadFrameInst (:bits32) %1: environment, [%VS2.u]: bits32
// CHECK-NEXT:  %45 = UBitsToNumberInst (:uint32) %44: bits32
// CHECK-NEXT:  %46 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %47 = SBitsToNumberInst (:int32) %46: bits32
// CHECK-NEXT:  %48 = BinaryMultiplyInst (:any) %45: uint32, %47: int32
// CHECK-NEXT:  %49 = CheckedTypeCastInst (:number) %48: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: number, [%VS2.x3]: number
// CHECK-NEXT:  %51 = LoadFrameInst (:bits32) %1: environment, [%VS2.u]: bits32
// CHECK-NEXT:  %52 = UBitsToNumberInst (:uint32) %51: bits32
// CHECK-NEXT:  %53 = UnaryMinusInst (:any) %52: uint32
// CHECK-NEXT:  %54 = CheckedTypeCastInst (:number) %53: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %54: number, [%VS2.x4]: number
// CHECK-NEXT:  %56 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %57 = SBitsToNumberInst (:int32) %56: bits32
// CHECK-NEXT:  %58 = BinaryModuloInst (:any) %57: int32, 7: uint31
// CHECK-NEXT:  %59 = CheckedTypeCastInst (:number) %58: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %59: number, [%VS2.x5]: number
// CHECK-NEXT:  %61 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %62 = SBitsToNumberInst (:int32) %61: bits32
// CHECK-NEXT:  %63 = AsNumberInst (:number) %62: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %63: number, [%VS2.x6]: number
// CHECK-NEXT:  %65 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %66 = SBitsToNumberInst (:int32) %65: bits32
// CHECK-NEXT:  %67 = BinaryDivideInst (:any) %66: int32, 2: uint31
// CHECK-NEXT:  %68 = CheckedTypeCastInst (:number) %67: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %68: number, [%VS2.x7]: number
// CHECK-NEXT:  %70 = LoadFrameInst (:bits32) %1: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %71 = LoadFrameInst (:any) %1: environment, [%VS2.a]: any
// CHECK-NEXT:  %72 = SBitsToNumberInst (:int32) %70: bits32
// CHECK-NEXT:  %73 = BinaryAddInst (:any) %72: int32, %71: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %73: any, [%VS2.x8]: any
// CHECK-NEXT:  %75 = LoadFrameInst (:any) %1: environment, [%VS2.a]: any
// CHECK-NEXT:        CondBranchInst %75: any, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %77 = LoadFrameInst (:string) %1: environment, [%VS2.s]: string
// CHECK-NEXT:  %78 = BinaryAddInst (:any) %77: string, "s": string
// CHECK-NEXT:  %79 = CheckedTypeCastInst (:string) %78: any, type(string)
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %81 = LoadFrameInst (:bits32) %1: environment, [%VS2.u]: bits32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %83 = PhiInst (:string|bits32) %81: bits32, %BB2, %79: string, %BB1
// CHECK-NEXT:        StoreFrameInst %1: environment, %83: string|bits32, [%VS2.x9]: string|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [i: bits32, u: bits32, o: exactObject(x: uint32), x1: bits32, x2: bits32, x3: bits32, x4: number]

// CHECK:function update(i: int32, u: uint32, o: exactObject(x: uint32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS3.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:exactObject(x: uint32)) %o: exactObject(x: uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: exactObject(x: uint32), [%VS3.o]: exactObject(x: uint32)
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS3.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS3.x4]: number
// CHECK-NEXT:  %14 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %15 = BAddInst (:bits32) %14: bits32, 1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS3.i]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: bits32, [%VS3.x1]: bits32
// CHECK-NEXT:  %18 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %19 = BSubInst (:bits32) %18: bits32, 1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: bits32, [%VS3.u]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: bits32, [%VS3.x2]: bits32
// CHECK-NEXT:  %22 = LoadFrameInst (:exactObject(x: uint32)) %1: environment, [%VS3.o]: exactObject(x: uint32)
// CHECK-NEXT:  %23 = PrLoadInst (:uint32) %22: exactObject(x: uint32), 0: uint31, "x": string
// CHECK-NEXT:  %24 = NumberToBitsInst (:bits32) %23: uint32
// CHECK-NEXT:  %25 = BAddInst (:bits32) %24: bits32, 1: bits32
// CHECK-NEXT:  %26 = UBitsToNumberInst (:uint32) %25: bits32
// CHECK-NEXT:        PrStoreInst %26: uint32, %22: exactObject(x: uint32), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, %24: bits32, [%VS3.x3]: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:exactObject(x: uint32)) %1: environment, [%VS3.o]: exactObject(x: uint32)
// CHECK-NEXT:  %30 = PrLoadInst (:uint32) %29: exactObject(x: uint32), 0: uint31, "x": string
// CHECK-NEXT:  %31 = NumberToBitsInst (:bits32) %30: uint32
// CHECK-NEXT:  %32 = BAddInst (:bits32) %31: bits32, 1: bits32
// CHECK-NEXT:  %33 = UBitsToNumberInst (:uint32) %32: bits32
// CHECK-NEXT:        PrStoreInst %33: uint32, %29: exactObject(x: uint32), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:  %35 = UBitsToNumberInst (:uint32) %32: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %35: uint32, [%VS3.x4]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [i: bits32, j: bits32, u: bits32, n: number, a: any, o: exactObject(x: int32)]

// CHECK:function compound(i: int32, j: int32, u: uint32, n: number, a: any, o: exactObject(x: int32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %j: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS4.j]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:number) %n: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: number, [%VS4.n]: number
// CHECK-NEXT:  %13 = LoadParamInst (:any) %a: any
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: any, [%VS4.a]: any
// CHECK-NEXT:  %15 = LoadParamInst (:exactObject(x: int32)) %o: exactObject(x: int32)
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: exactObject(x: int32), [%VS4.o]: exactObject(x: int32)
// CHECK-NEXT:  %17 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %18 = LoadFrameInst (:bits32) %1: environment, [%VS4.j]: bits32
// CHECK-NEXT:  %19 = BAddInst (:bits32) %17: bits32, %18: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %21 = LoadFrameInst (:exactObject(x: int32)) %1: environment, [%VS4.o]: exactObject(x: int32)
// CHECK-NEXT:  %22 = PrLoadInst (:int32) %21: exactObject(x: int32), 0: uint31, "x": string
// CHECK-NEXT:  %23 = NumberToBitsInst (:bits32) %22: int32
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %25 = BSubInst (:bits32) %23: bits32, %24: bits32
// CHECK-NEXT:  %26 = SBitsToNumberInst (:int32) %25: bits32
// CHECK-NEXT:        PrStoreInst %26: int32, %21: exactObject(x: int32), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %29 = BMulInst (:bits32) %28: bits32, 3: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %29: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %31 = LoadFrameInst (:bits32) %1: environment, [%VS4.u]: bits32
// CHECK-NEXT:  %32 = UModInst (:bits32) %31: bits32, 10: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %32: bits32, [%VS4.u]: bits32
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %35 = SBitsToNumberInst (:int32) %34: bits32
// CHECK-NEXT:  %36 = LoadFrameInst (:any) %1: environment, [%VS4.a]: any
// CHECK-NEXT:  %37 = BinaryAddInst (:any) %35: int32, %36: any
// CHECK-NEXT:  %38 = CheckedTypeCastInst (:number) %37: any, type(number)
// CHECK-NEXT:  %39 = NumberToBitsInst (:bits32) %38: number
// CHECK-NEXT:  %40 = SBitsToNumberInst (:int32) %39: bits32
// CHECK-NEXT:  %41 = FNotEqualInst (:boolean) %40: int32, %38: number
// CHECK-NEXT:        CondBranchInst %41: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %39: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %45 = LoadFrameInst (:number) %1: environment, [%VS4.n]: number
// CHECK-NEXT:  %46 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %47 = SBitsToNumberInst (:int32) %46: bits32
// CHECK-NEXT:  %48 = BinaryAddInst (:any) %45: number, %47: int32
// CHECK-NEXT:  %49 = CheckedTypeCastInst (:number) %48: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: number, [%VS4.n]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [i: bits32, j: bits32, u: bits32, v: bits32, x1: boolean, x2: boolean, x3: boolean, x4: boolean, x5: boolean, x6: boolean, x7: boolean, x8: boolean, x9: boolean, x10: boolean]

// CHECK:function comparisons(i: int32, j: int32, u: uint32, v: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS5.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %j: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS5.j]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:bits32) %8: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: bits32, [%VS5.u]: bits32
// CHECK-NEXT:  %11 = LoadParamInst (:uint32) %v: uint32
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS5.v]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x1]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x2]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x3]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x4]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x5]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x6]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x7]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x8]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x9]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS5.x10]: boolean
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %25 = LoadFrameInst (:bits32) %1: environment, [%VS5.j]: bits32
// CHECK-NEXT:  %26 = SLessInst (:boolean) %24: bits32, %25: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: boolean, [%VS5.x1]: boolean
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %29 = SLessEqInst (:boolean) %28: bits32, 5: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %29: boolean, [%VS5.x2]: boolean
// CHECK-NEXT:  %31 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %32 = SLessInst (:boolean) %31: bits32, -5: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %32: boolean, [%VS5.x3]: boolean
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %35 = LoadFrameInst (:bits32) %1: environment, [%VS5.j]: bits32
// CHECK-NEXT:  %36 = SLessEqInst (:boolean) %35: bits32, %34: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %36: boolean, [%VS5.x4]: boolean
// CHECK-NEXT:  %38 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %39 = LoadFrameInst (:bits32) %1: environment, [%VS5.v]: bits32
// CHECK-NEXT:  %40 = ULessInst (:boolean) %38: bits32, %39: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %40: boolean, [%VS5.x5]: boolean
// CHECK-NEXT:  %42 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %43 = ULessEqInst (:boolean) %42: bits32, 5: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %43: boolean, [%VS5.x6]: boolean
// CHECK-NEXT:  %45 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %46 = ULessInst (:boolean) %45: bits32, -1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %46: boolean, [%VS5.x7]: boolean
// CHECK-NEXT:  %48 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %49 = LoadFrameInst (:bits32) %1: environment, [%VS5.v]: bits32
// CHECK-NEXT:  %50 = ULessEqInst (:boolean) %49: bits32, %48: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %50: boolean, [%VS5.x8]: boolean
// CHECK-NEXT:  %52 = LoadFrameInst (:bits32) %1: environment, [%VS5.i]: bits32
// CHECK-NEXT:  %53 = LoadFrameInst (:bits32) %1: environment, [%VS5.j]: bits32
// CHECK-NEXT:  %54 = BEqInst (:boolean) %52: bits32, %53: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %54: boolean, [%VS5.x9]: boolean
// CHECK-NEXT:  %56 = LoadFrameInst (:bits32) %1: environment, [%VS5.u]: bits32
// CHECK-NEXT:  %57 = BNeqInst (:boolean) 5: bits32, %56: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %57: boolean, [%VS5.x10]: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [i: bits32, u: bits32, n: number, x: undefined|null|bits32, x1: boolean, x2: boolean, x3: boolean, x4: boolean, x5: boolean, x6: boolean, x7: boolean, x8: boolean]

// CHECK:function otherComparisons(i: int32, u: uint32, n: number, x: undefined|null|uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS6.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS6.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: number, [%VS6.n]: number
// CHECK-NEXT:  %10 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %11 = NumberToBitsInst (:undefined|null|bits32) %10: undefined|null|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: undefined|null|bits32, [%VS6.x]: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x1]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x2]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x3]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x4]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x5]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x6]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x7]: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, false: boolean, [%VS6.x8]: boolean
// CHECK-NEXT:  %21 = LoadFrameInst (:bits32) %1: environment, [%VS6.i]: bits32
// CHECK-NEXT:  %22 = SBitsToNumberInst (:int32) %21: bits32
// CHECK-NEXT:  %23 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %24 = UBitsToNumberInst (:uint32) %23: bits32
// CHECK-NEXT:  %25 = BinaryLessThanInst (:boolean) %22: int32, %24: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: boolean, [%VS6.x1]: boolean
// CHECK-NEXT:  %27 = LoadFrameInst (:bits32) %1: environment, [%VS6.i]: bits32
// CHECK-NEXT:  %28 = SBitsToNumberInst (:int32) %27: bits32
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %30 = UBitsToNumberInst (:uint32) %29: bits32
// CHECK-NEXT:  %31 = BinaryStrictlyEqualInst (:boolean) %28: int32, %30: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %31: boolean, [%VS6.x2]: boolean
// CHECK-NEXT:  %33 = LoadFrameInst (:bits32) %1: environment, [%VS6.i]: bits32
// CHECK-NEXT:  %34 = SBitsToNumberInst (:int32) %33: bits32
// CHECK-NEXT:  %35 = LoadFrameInst (:number) %1: environment, [%VS6.n]: number
// CHECK-NEXT:  %36 = BinaryLessThanInst (:boolean) %34: int32, %35: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %36: boolean, [%VS6.x3]: boolean
// CHECK-NEXT:  %38 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %39 = UBitsToNumberInst (:uint32) %38: bits32
// CHECK-NEXT:  %40 = BinaryGreaterThanInst (:boolean) %39: uint32, -1: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %40: boolean, [%VS6.x4]: boolean
// CHECK-NEXT:  %42 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS6.x]: undefined|null|bits32
// CHECK-NEXT:  %43 = BinaryStrictlyEqualInst (:boolean) %42: undefined|null|bits32, null: null
// CHECK-NEXT:        StoreFrameInst %1: environment, %43: boolean, [%VS6.x5]: boolean
// CHECK-NEXT:  %45 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS6.x]: undefined|null|bits32
// CHECK-NEXT:  %46 = BinaryStrictlyNotEqualInst (:boolean) undefined: undefined, %45: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %46: boolean, [%VS6.x6]: boolean
// CHECK-NEXT:  %48 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS6.x]: undefined|null|bits32
// CHECK-NEXT:  %49 = BinaryEqualInst (:boolean) %48: undefined|null|bits32, null: null
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: boolean, [%VS6.x7]: boolean
// CHECK-NEXT:  %51 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS6.x]: undefined|null|bits32
// CHECK-NEXT:  %52 = UBitsToNumberInst (:undefined|null|uint32) %51: undefined|null|bits32
// CHECK-NEXT:  %53 = LoadFrameInst (:bits32) %1: environment, [%VS6.u]: bits32
// CHECK-NEXT:  %54 = UBitsToNumberInst (:uint32) %53: bits32
// CHECK-NEXT:  %55 = BinaryStrictlyEqualInst (:boolean) %52: undefined|null|uint32, %54: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %55: boolean, [%VS6.x8]: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [i: bits32, u: bits32, n: number, x1: bits32, x2: bits32, x3: bits32, x4: bits32, x5: bits32, x6: bits32, x7: bits32, x8: bits32, x9: number]

// CHECK:function bits(i: int32, u: uint32, n: number): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS7.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS7.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: number, [%VS7.n]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x4]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x5]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x6]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x7]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS7.x8]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS7.x9]: number
// CHECK-NEXT:  %19 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %20 = LoadFrameInst (:bits32) %1: environment, [%VS7.u]: bits32
// CHECK-NEXT:  %21 = BOrInst (:bits32) %19: bits32, %20: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: bits32, [%VS7.x1]: bits32
// CHECK-NEXT:  %23 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %24 = LoadFrameInst (:number) %1: environment, [%VS7.n]: number
// CHECK-NEXT:  %25 = NumberToBitsInst (:bits32) %24: number
// CHECK-NEXT:  %26 = BXorInst (:bits32) %23: bits32, %25: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: bits32, [%VS7.x2]: bits32
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS7.u]: bits32
// CHECK-NEXT:  %29 = BAndInst (:bits32) %28: bits32, 255: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %29: bits32, [%VS7.x3]: bits32
// CHECK-NEXT:  %31 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %32 = BShlInst (:bits32) %31: bits32, 2: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %32: bits32, [%VS7.x4]: bits32
// CHECK-NEXT:  %34 = LoadFrameInst (:bits32) %1: environment, [%VS7.u]: bits32
// CHECK-NEXT:  %35 = SShrInst (:bits32) %34: bits32, 1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %35: bits32, [%VS7.x5]: bits32
// CHECK-NEXT:  %37 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %38 = UShrInst (:bits32) %37: bits32, 0: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %38: bits32, [%VS7.x6]: bits32
// CHECK-NEXT:  %40 = LoadFrameInst (:bits32) %1: environment, [%VS7.u]: bits32
// CHECK-NEXT:  %41 = BXorInst (:bits32) %40: bits32, -1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %41: bits32, [%VS7.x7]: bits32
// CHECK-NEXT:  %43 = LoadFrameInst (:number) %1: environment, [%VS7.n]: number
// CHECK-NEXT:  %44 = NumberToBitsInst (:bits32) %43: number
// CHECK-NEXT:  %45 = UShrInst (:bits32) %44: bits32, 1: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %45: bits32, [%VS7.x8]: bits32
// CHECK-NEXT:  %47 = LoadFrameInst (:number) %1: environment, [%VS7.n]: number
// CHECK-NEXT:  %48 = BinaryOrInst (:any) %47: number, 0: uint31
// CHECK-NEXT:  %49 = CheckedTypeCastInst (:number) %48: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %49: number, [%VS7.x9]: number
// CHECK-NEXT:  %51 = LoadFrameInst (:bits32) %1: environment, [%VS7.u]: bits32
// CHECK-NEXT:  %52 = BAndInst (:bits32) %51: bits32, 15: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %52: bits32, [%VS7.u]: bits32
// CHECK-NEXT:  %54 = LoadFrameInst (:number) %1: environment, [%VS7.n]: number
// CHECK-NEXT:  %55 = NumberToBitsInst (:bits32) %54: number
// CHECK-NEXT:  %56 = LoadFrameInst (:bits32) %1: environment, [%VS7.i]: bits32
// CHECK-NEXT:  %57 = BOrInst (:bits32) %55: bits32, %56: bits32
// CHECK-NEXT:  %58 = SBitsToNumberInst (:int32) %57: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %58: int32, [%VS7.n]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [i: bits32, a: any, x1: bits32, x2: bits32, x3: number]

// CHECK:function bitsOfAny(i: int32, a: any): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS8.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: any, [%VS8.a]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS8.x1]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS8.x2]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS8.x3]: number
// CHECK-NEXT:  %10 = LoadFrameInst (:any) %1: environment, [%VS8.a]: any
// CHECK-NEXT:  %11 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %12 = SBitsToNumberInst (:int32) %11: bits32
// CHECK-NEXT:  %13 = BinaryOrInst (:any) %10: any, %12: int32
// CHECK-NEXT:  %14 = UnionNarrowTrustedInst (:int32) %13: any
// CHECK-NEXT:  %15 = NumberToBitsInst (:bits32) %14: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS8.x1]: bits32
// CHECK-NEXT:  %17 = LoadFrameInst (:any) %1: environment, [%VS8.a]: any
// CHECK-NEXT:  %18 = BinaryUnsignedRightShiftInst (:any) %17: any, 1: uint31
// CHECK-NEXT:  %19 = UnionNarrowTrustedInst (:uint32) %18: any
// CHECK-NEXT:  %20 = NumberToBitsInst (:bits32) %19: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %20: bits32, [%VS8.x2]: bits32
// CHECK-NEXT:  %22 = LoadFrameInst (:any) %1: environment, [%VS8.a]: any
// CHECK-NEXT:  %23 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %24 = SBitsToNumberInst (:int32) %23: bits32
// CHECK-NEXT:  %25 = BinaryAndInst (:any) %22: any, %24: int32
// CHECK-NEXT:  %26 = CheckedTypeCastInst (:number) %25: any, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: number, [%VS8.x3]: number
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %29 = SBitsToNumberInst (:int32) %28: bits32
// CHECK-NEXT:  %30 = LoadFrameInst (:any) %1: environment, [%VS8.a]: any
// CHECK-NEXT:  %31 = BinaryXorInst (:any) %29: int32, %30: any
// CHECK-NEXT:  %32 = UnionNarrowTrustedInst (:int32) %31: any
// CHECK-NEXT:  %33 = NumberToBitsInst (:bits32) %32: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %33: bits32, [%VS8.i]: bits32
// CHECK-NEXT:  %35 = LoadFrameInst (:any) %1: environment, [%VS8.a]: any
// CHECK-NEXT:  %36 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %37 = SBitsToNumberInst (:int32) %36: bits32
// CHECK-NEXT:  %38 = BinaryLeftShiftInst (:any) %35: any, %37: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %38: any, [%VS8.a]: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS9 [a: array(int32), i: bits32, u: bits32, n: number, s: string, x1: bits32, x2: bits32, x3: bits32, x4: string]

// CHECK:function index(a: array(int32), i: int32, u: uint32, n: number, s: string): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS9: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(int32)) %a: array(int32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(int32), [%VS9.a]: array(int32)
// CHECK-NEXT:  %4 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: bits32, [%VS9.i]: bits32
// CHECK-NEXT:  %7 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: bits32, [%VS9.u]: bits32
// CHECK-NEXT:  %10 = LoadParamInst (:number) %n: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: number, [%VS9.n]: number
// CHECK-NEXT:  %12 = LoadParamInst (:string) %s: string
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: string, [%VS9.s]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS9.x1]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS9.x2]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS9.x3]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS9.x4]: string
// CHECK-NEXT:  %18 = LoadFrameInst (:array(int32)) %1: environment, [%VS9.a]: array(int32)
// CHECK-NEXT:  %19 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %20 = FastArrayLoadInst (:int32) %18: array(int32), %19: bits32
// CHECK-NEXT:  %21 = NumberToBitsInst (:bits32) %20: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: bits32, [%VS9.x1]: bits32
// CHECK-NEXT:  %23 = LoadFrameInst (:array(int32)) %1: environment, [%VS9.a]: array(int32)
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS9.u]: bits32
// CHECK-NEXT:  %25 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %26 = SBitsToNumberInst (:int32) %25: bits32
// CHECK-NEXT:        FastArrayStoreInst %26: int32, %23: array(int32), %24: bits32
// CHECK-NEXT:  %28 = LoadFrameInst (:array(int32)) %1: environment, [%VS9.a]: array(int32)
// CHECK-NEXT:  %29 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %30 = BAddInst (:bits32) %29: bits32, 1: bits32
// CHECK-NEXT:  %31 = FastArrayLoadInst (:int32) %28: array(int32), %30: bits32
// CHECK-NEXT:  %32 = NumberToBitsInst (:bits32) %31: int32
// CHECK-NEXT:  %33 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %34 = BAddInst (:bits32) %32: bits32, %33: bits32
// CHECK-NEXT:  %35 = SBitsToNumberInst (:int32) %34: bits32
// CHECK-NEXT:        FastArrayStoreInst %35: int32, %28: array(int32), %30: bits32
// CHECK-NEXT:  %37 = LoadFrameInst (:array(int32)) %1: environment, [%VS9.a]: array(int32)
// CHECK-NEXT:  %38 = FastArrayLoadInst (:int32) %37: array(int32), 5: uint31
// CHECK-NEXT:  %39 = NumberToBitsInst (:bits32) %38: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %39: bits32, [%VS9.x2]: bits32
// CHECK-NEXT:  %41 = LoadFrameInst (:array(int32)) %1: environment, [%VS9.a]: array(int32)
// CHECK-NEXT:  %42 = LoadFrameInst (:number) %1: environment, [%VS9.n]: number
// CHECK-NEXT:  %43 = FastArrayLoadInst (:int32) %41: array(int32), %42: number
// CHECK-NEXT:  %44 = NumberToBitsInst (:bits32) %43: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %44: bits32, [%VS9.x3]: bits32
// CHECK-NEXT:  %46 = LoadFrameInst (:string) %1: environment, [%VS9.s]: string
// CHECK-NEXT:  %47 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:  %48 = SBitsToNumberInst (:int32) %47: bits32
// CHECK-NEXT:  %49 = LoadPropertyInst (:undefined|string) %46: string, %48: int32
// CHECK-NEXT:  %50 = CheckedTypeCastInst (:string) %49: undefined|string, type(string)
// CHECK-NEXT:        StoreFrameInst %1: environment, %50: string, [%VS9.x4]: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
