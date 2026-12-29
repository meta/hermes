/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -fno-std-globals -O -dump-ir %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// With optimization, there is no number and no conversion in a loop that only
// computes with i32 or with u32.

'use strict';

(function () {

function sum(n: i32): i32 {
  'noinline';
  let s: i32 = 0;
  for (let i: i32 = 0; i < n; ++i) s += i;
  return s;
}

function sumUnsigned(n: u32): u32 {
  'noinline';
  let s: u32 = 0;
  for (let i: u32 = 0; i < n; ++i) s += i;
  return s;
}

function xorshift(x: i32, n: i32): i32 {
  'noinline';
  for (let i: i32 = 0; i < n; ++i) {
    x ^= x << 13;
    x ^= x >>> 17;
    x ^= x << 5;
  }
  return x;
}

function hash(h: i32, n: i32): i32 {
  'noinline';
  for (let i: i32 = 0; i < n; ++i) h = (h * 31 + i) | 0;
  return h;
}

function select(c: boolean, a: i32, b: i32, n: i32): i32 {
  'noinline';
  let s: i32 = 0;
  while (n) {
    s += c ? a : b;
    n--;
  }
  return s;
}

// Both results of the inlined function are converted to numbers, and then the
// one that is selected to a raw integer.
function next(x: u32): u32 {
  if (x & 1) return x * 3 + 1;
  return x >>> 1;
}
function inlined(x: u32, n: u32): u32 {
  'noinline';
  for (let i: u32 = 0; i < n; ++i) x = next(x);
  return x;
}

function multiply(h: i32, n: i32): i32 {
  'noinline';
  for (let i: i32 = 0; i < n; ++i) h = Math.imul(h, 16777619) ^ i;
  return h;
}

// A variable that a closure changes stays in the scope, and is raw there. The
// argument of a call is a number.
function captured(n: i32): i32 {
  'noinline';
  let count: i32 = 0;
  const add = (x: i32): void => {
    'noinline';
    count += x;
  };
  for (let i: i32 = 0; i < n; ++i) add(i);
  return count;
}

// The compiler does not know the arguments.
const values: any = JSON.parse('{"n": 5, "one": 1, "c": true}');
print(sum(values.n), sumUnsigned(values.n), xorshift(values.one, values.n));
print(hash(values.one, values.n), multiply(values.one, values.n));
print(select(values.c, values.one, values.n, values.n));
print(inlined(values.n, values.n), captured(values.n));
})();

// EXEC: 10 10 -1896278063
// EXEC-NEXT: 28660961 1388677043
// EXEC-NEXT: 5
// EXEC-NEXT: 1 10

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:function((int32) => int32)) empty: any, empty: any, %sum(): functionCode((int32) => int32)
// CHECK-NEXT:  %1 = CreateFunctionInst (:function((uint32) => uint32)) empty: any, empty: any, %sumUnsigned(): functionCode((uint32) => uint32)
// CHECK-NEXT:  %2 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %xorshift(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %3 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %hash(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((boolean, int32, int32, int32) => int32)) empty: any, empty: any, %select(): functionCode((boolean, int32, int32, int32) => int32)
// CHECK-NEXT:  %5 = CreateFunctionInst (:function((uint32, uint32) => uint32)) empty: any, empty: any, %inlined(): functionCode((uint32, uint32) => uint32)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %multiply(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %7 = CreateFunctionInst (:function((int32) => int32)) empty: any, empty: any, %captured(): functionCode((int32) => int32)
// CHECK-NEXT:  %8 = CallBuiltinInst (:any) [JSON.parse]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, "{\\\"n\\\": 5, \\\"one\\\": 1, \\\"c\\\": true}": string
// CHECK-NEXT:  %9 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %10 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:number) %10: any, type(number)
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: number
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:  %14 = FNotEqualInst (:boolean) %13: int32, %11: number
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB28, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %16 = CallInst [njsf] (:int32) %0: function((int32) => int32), %sum(): functionCode((int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %13: int32
// CHECK-NEXT:  %17 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %18 = CheckedTypeCastInst (:number) %17: any, type(number)
// CHECK-NEXT:  %19 = NumberToBitsInst (:bits32) %18: number
// CHECK-NEXT:  %20 = UBitsToNumberInst (:uint32) %19: bits32
// CHECK-NEXT:  %21 = FNotEqualInst (:boolean) %20: uint32, %18: number
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB27, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %23 = CallInst [njsf] (:uint32) %1: function((uint32) => uint32), %sumUnsigned(): functionCode((uint32) => uint32), true: boolean, empty: any, undefined: undefined, 0: uint31, %20: uint32
// CHECK-NEXT:  %24 = LoadPropertyInst (:any) %8: any, "one": string
// CHECK-NEXT:  %25 = CheckedTypeCastInst (:number) %24: any, type(number)
// CHECK-NEXT:  %26 = NumberToBitsInst (:bits32) %25: number
// CHECK-NEXT:  %27 = SBitsToNumberInst (:int32) %26: bits32
// CHECK-NEXT:  %28 = FNotEqualInst (:boolean) %27: int32, %25: number
// CHECK-NEXT:        CondBranchInst %28: boolean, %BB26, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %30 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %31 = CheckedTypeCastInst (:number) %30: any, type(number)
// CHECK-NEXT:  %32 = NumberToBitsInst (:bits32) %31: number
// CHECK-NEXT:  %33 = SBitsToNumberInst (:int32) %32: bits32
// CHECK-NEXT:  %34 = FNotEqualInst (:boolean) %33: int32, %31: number
// CHECK-NEXT:        CondBranchInst %34: boolean, %BB25, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %36 = CallInst [njsf] (:int32) %2: function((int32, int32) => int32), %xorshift(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %27: int32, %33: int32
// CHECK-NEXT:  %37 = CallInst (:any) %9: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %16: int32, %23: uint32, %36: int32
// CHECK-NEXT:  %38 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %39 = LoadPropertyInst (:any) %8: any, "one": string
// CHECK-NEXT:  %40 = CheckedTypeCastInst (:number) %39: any, type(number)
// CHECK-NEXT:  %41 = NumberToBitsInst (:bits32) %40: number
// CHECK-NEXT:  %42 = SBitsToNumberInst (:int32) %41: bits32
// CHECK-NEXT:  %43 = FNotEqualInst (:boolean) %42: int32, %40: number
// CHECK-NEXT:        CondBranchInst %43: boolean, %BB24, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %45 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %46 = CheckedTypeCastInst (:number) %45: any, type(number)
// CHECK-NEXT:  %47 = NumberToBitsInst (:bits32) %46: number
// CHECK-NEXT:  %48 = SBitsToNumberInst (:int32) %47: bits32
// CHECK-NEXT:  %49 = FNotEqualInst (:boolean) %48: int32, %46: number
// CHECK-NEXT:        CondBranchInst %49: boolean, %BB23, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %51 = CallInst [njsf] (:int32) %3: function((int32, int32) => int32), %hash(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %42: int32, %48: int32
// CHECK-NEXT:  %52 = LoadPropertyInst (:any) %8: any, "one": string
// CHECK-NEXT:  %53 = CheckedTypeCastInst (:number) %52: any, type(number)
// CHECK-NEXT:  %54 = NumberToBitsInst (:bits32) %53: number
// CHECK-NEXT:  %55 = SBitsToNumberInst (:int32) %54: bits32
// CHECK-NEXT:  %56 = FNotEqualInst (:boolean) %55: int32, %53: number
// CHECK-NEXT:        CondBranchInst %56: boolean, %BB22, %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %58 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %59 = CheckedTypeCastInst (:number) %58: any, type(number)
// CHECK-NEXT:  %60 = NumberToBitsInst (:bits32) %59: number
// CHECK-NEXT:  %61 = SBitsToNumberInst (:int32) %60: bits32
// CHECK-NEXT:  %62 = FNotEqualInst (:boolean) %61: int32, %59: number
// CHECK-NEXT:        CondBranchInst %62: boolean, %BB21, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %64 = CallInst [njsf] (:int32) %6: function((int32, int32) => int32), %multiply(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %55: int32, %61: int32
// CHECK-NEXT:  %65 = CallInst (:any) %38: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %51: int32, %64: int32
// CHECK-NEXT:  %66 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %67 = LoadPropertyInst (:any) %8: any, "c": string
// CHECK-NEXT:  %68 = CheckedTypeCastInst (:boolean) %67: any, type(boolean)
// CHECK-NEXT:  %69 = LoadPropertyInst (:any) %8: any, "one": string
// CHECK-NEXT:  %70 = CheckedTypeCastInst (:number) %69: any, type(number)
// CHECK-NEXT:  %71 = NumberToBitsInst (:bits32) %70: number
// CHECK-NEXT:  %72 = SBitsToNumberInst (:int32) %71: bits32
// CHECK-NEXT:  %73 = FNotEqualInst (:boolean) %72: int32, %70: number
// CHECK-NEXT:        CondBranchInst %73: boolean, %BB20, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %75 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %76 = CheckedTypeCastInst (:number) %75: any, type(number)
// CHECK-NEXT:  %77 = NumberToBitsInst (:bits32) %76: number
// CHECK-NEXT:  %78 = SBitsToNumberInst (:int32) %77: bits32
// CHECK-NEXT:  %79 = FNotEqualInst (:boolean) %78: int32, %76: number
// CHECK-NEXT:        CondBranchInst %79: boolean, %BB19, %BB10
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %81 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %82 = CheckedTypeCastInst (:number) %81: any, type(number)
// CHECK-NEXT:  %83 = NumberToBitsInst (:bits32) %82: number
// CHECK-NEXT:  %84 = SBitsToNumberInst (:int32) %83: bits32
// CHECK-NEXT:  %85 = FNotEqualInst (:boolean) %84: int32, %82: number
// CHECK-NEXT:        CondBranchInst %85: boolean, %BB18, %BB11
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  %87 = CallInst [njsf] (:int32) %4: function((boolean, int32, int32, int32) => int32), %select(): functionCode((boolean, int32, int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %68: boolean, %72: int32, %78: int32, %84: int32
// CHECK-NEXT:  %88 = CallInst (:any) %66: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %87: int32
// CHECK-NEXT:  %89 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %90 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %91 = CheckedTypeCastInst (:number) %90: any, type(number)
// CHECK-NEXT:  %92 = NumberToBitsInst (:bits32) %91: number
// CHECK-NEXT:  %93 = UBitsToNumberInst (:uint32) %92: bits32
// CHECK-NEXT:  %94 = FNotEqualInst (:boolean) %93: uint32, %91: number
// CHECK-NEXT:        CondBranchInst %94: boolean, %BB17, %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %96 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %97 = CheckedTypeCastInst (:number) %96: any, type(number)
// CHECK-NEXT:  %98 = NumberToBitsInst (:bits32) %97: number
// CHECK-NEXT:  %99 = UBitsToNumberInst (:uint32) %98: bits32
// CHECK-NEXT:  %100 = FNotEqualInst (:boolean) %99: uint32, %97: number
// CHECK-NEXT:         CondBranchInst %100: boolean, %BB16, %BB13
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %102 = CallInst [njsf] (:uint32) %5: function((uint32, uint32) => uint32), %inlined(): functionCode((uint32, uint32) => uint32), true: boolean, empty: any, undefined: undefined, 0: uint31, %93: uint32, %99: uint32
// CHECK-NEXT:  %103 = LoadPropertyInst (:any) %8: any, "n": string
// CHECK-NEXT:  %104 = CheckedTypeCastInst (:number) %103: any, type(number)
// CHECK-NEXT:  %105 = NumberToBitsInst (:bits32) %104: number
// CHECK-NEXT:  %106 = SBitsToNumberInst (:int32) %105: bits32
// CHECK-NEXT:  %107 = FNotEqualInst (:boolean) %106: int32, %104: number
// CHECK-NEXT:         CondBranchInst %107: boolean, %BB15, %BB14
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %109 = CallInst [njsf] (:int32) %7: function((int32) => int32), %captured(): functionCode((int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %106: int32
// CHECK-NEXT:  %110 = CallInst (:any) %89: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %102: uint32, %109: int32
// CHECK-NEXT:         ReturnInst undefined: undefined
// CHECK-NEXT:%BB15:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB16:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB17:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB18:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB19:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB20:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB21:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB22:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB23:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB24:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB25:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB26:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB27:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB28:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:function_end

// CHECK:function sum(n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: int32
// CHECK-NEXT:  %2 = SLessInst (:boolean) 0: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:bits32) 0: bits32, %BB0, %7: bits32, %BB1
// CHECK-NEXT:  %5 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %6 = BAddInst (:bits32) %5: bits32, %4: bits32
// CHECK-NEXT:  %7 = BAddInst (:bits32) %4: bits32, 1: bits32
// CHECK-NEXT:  %8 = SLessInst (:boolean) %7: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %8: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %10 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %11 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:        ReturnInst %11: int32
// CHECK-NEXT:function_end

// CHECK:function sumUnsigned(n: uint32): uint32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:uint32) %n: uint32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: uint32
// CHECK-NEXT:  %2 = ULessInst (:boolean) 0: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:bits32) 0: bits32, %BB0, %7: bits32, %BB1
// CHECK-NEXT:  %5 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %6 = BAddInst (:bits32) %5: bits32, %4: bits32
// CHECK-NEXT:  %7 = BAddInst (:bits32) %4: bits32, 1: bits32
// CHECK-NEXT:  %8 = ULessInst (:boolean) %7: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %8: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %10 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %11 = UBitsToNumberInst (:uint32) %10: bits32
// CHECK-NEXT:        ReturnInst %11: uint32
// CHECK-NEXT:function_end

// CHECK:function xorshift(x: int32, n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:int32) %x: int32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: int32
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:  %4 = SLessInst (:boolean) 0: bits32, %3: bits32
// CHECK-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:bits32) 0: bits32, %BB0, %14: bits32, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %1: bits32, %BB0, %13: bits32, %BB1
// CHECK-NEXT:  %8 = BShlInst (:bits32) %7: bits32, 13: bits32
// CHECK-NEXT:  %9 = BXorInst (:bits32) %7: bits32, %8: bits32
// CHECK-NEXT:  %10 = UShrInst (:bits32) %9: bits32, 17: bits32
// CHECK-NEXT:  %11 = BXorInst (:bits32) %9: bits32, %10: bits32
// CHECK-NEXT:  %12 = BShlInst (:bits32) %11: bits32, 5: bits32
// CHECK-NEXT:  %13 = BXorInst (:bits32) %11: bits32, %12: bits32
// CHECK-NEXT:  %14 = BAddInst (:bits32) %6: bits32, 1: bits32
// CHECK-NEXT:  %15 = SLessInst (:boolean) %14: bits32, %3: bits32
// CHECK-NEXT:        CondBranchInst %15: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %17 = PhiInst (:bits32) %1: bits32, %BB0, %13: bits32, %BB1
// CHECK-NEXT:  %18 = SBitsToNumberInst (:int32) %17: bits32
// CHECK-NEXT:        ReturnInst %18: int32
// CHECK-NEXT:function_end

// CHECK:function hash(h: int32, n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:int32) %h: int32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: int32
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:  %4 = SLessInst (:boolean) 0: bits32, %3: bits32
// CHECK-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:bits32) 0: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %1: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %8 = BMulInst (:bits32) %7: bits32, 31: bits32
// CHECK-NEXT:  %9 = BAddInst (:bits32) %8: bits32, %6: bits32
// CHECK-NEXT:  %10 = BAddInst (:bits32) %6: bits32, 1: bits32
// CHECK-NEXT:  %11 = SLessInst (:boolean) %10: bits32, %3: bits32
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %13 = PhiInst (:bits32) %1: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %13: bits32
// CHECK-NEXT:        ReturnInst %14: int32
// CHECK-NEXT:function_end

// CHECK:function select(c: boolean, a: int32, b: int32, n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %a: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:  %3 = LoadParamInst (:int32) %b: int32
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %3: int32
// CHECK-NEXT:  %5 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: int32
// CHECK-NEXT:  %7 = BNeqInst (:boolean) %6: bits32, 0: bits32
// CHECK-NEXT:       CondBranchInst %7: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %9 = PhiInst (:bits32) 0: bits32, %BB0, %17: bits32, %BB4
// CHECK-NEXT:  %10 = PhiInst (:bits32) %6: bits32, %BB0, %18: bits32, %BB4
// CHECK-NEXT:        CondBranchInst %0: boolean, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %12 = PhiInst (:bits32) 0: bits32, %BB0, %17: bits32, %BB4
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:        ReturnInst %13: int32
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %16 = PhiInst (:bits32) %2: bits32, %BB3, %4: bits32, %BB1
// CHECK-NEXT:  %17 = BAddInst (:bits32) %9: bits32, %16: bits32
// CHECK-NEXT:  %18 = BSubInst (:bits32) %10: bits32, 1: bits32
// CHECK-NEXT:  %19 = BNeqInst (:boolean) %18: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %19: boolean, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function inlined(x: uint32, n: uint32): uint32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:uint32) %x: uint32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: uint32
// CHECK-NEXT:  %2 = LoadParamInst (:uint32) %n: uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: uint32
// CHECK-NEXT:  %4 = ULessInst (:boolean) 0: bits32, %3: bits32
// CHECK-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:bits32) 0: bits32, %BB0, %15: bits32, %BB3
// CHECK-NEXT:  %7 = PhiInst (:bits32) %1: bits32, %BB0, %14: bits32, %BB3
// CHECK-NEXT:  %8 = BAndInst (:bits32) %7: bits32, 1: bits32
// CHECK-NEXT:  %9 = BNeqInst (:boolean) %8: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %9: boolean, %BB5, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %11 = PhiInst (:bits32) %1: bits32, %BB0, %14: bits32, %BB3
// CHECK-NEXT:  %12 = UBitsToNumberInst (:uint32) %11: bits32
// CHECK-NEXT:        ReturnInst %12: uint32
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %14 = PhiInst (:bits32) %18: bits32, %BB4, %21: bits32, %BB5
// CHECK-NEXT:  %15 = BAddInst (:bits32) %6: bits32, 1: bits32
// CHECK-NEXT:  %16 = ULessInst (:boolean) %15: bits32, %3: bits32
// CHECK-NEXT:        CondBranchInst %16: boolean, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %18 = UShrInst (:bits32) %7: bits32, 1: bits32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %20 = BMulInst (:bits32) %7: bits32, 3: bits32
// CHECK-NEXT:  %21 = BAddInst (:bits32) %20: bits32, 1: bits32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:function_end

// CHECK:function multiply(h: int32, n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:int32) %h: int32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: int32
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:  %4 = SLessInst (:boolean) 0: bits32, %3: bits32
// CHECK-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %6 = PhiInst (:bits32) 0: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %7 = PhiInst (:bits32) %1: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %8 = BMulInst (:bits32) %7: bits32, 16777619: bits32
// CHECK-NEXT:  %9 = BXorInst (:bits32) %8: bits32, %6: bits32
// CHECK-NEXT:  %10 = BAddInst (:bits32) %6: bits32, 1: bits32
// CHECK-NEXT:  %11 = SLessInst (:boolean) %10: bits32, %3: bits32
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %13 = PhiInst (:bits32) %1: bits32, %BB0, %9: bits32, %BB1
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %13: bits32
// CHECK-NEXT:        ReturnInst %14: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [count: bits32]

// CHECK:function captured(n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:       StoreFrameInst %0: environment, 0: bits32, [%VS0.count]: bits32
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((int32) => undefined)) %0: environment, %VS0: any, %add(): functionCode((int32) => undefined)
// CHECK-NEXT:  %5 = SLessInst (:boolean) 0: bits32, %2: bits32
// CHECK-NEXT:       CondBranchInst %5: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %7 = PhiInst (:bits32) 0: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %8 = SBitsToNumberInst (:int32) %7: bits32
// CHECK-NEXT:  %9 = CallInst [njsf] (:undefined) %4: function((int32) => undefined), %add(): functionCode((int32) => undefined), true: boolean, %0: environment, undefined: undefined, 0: uint31, %8: int32
// CHECK-NEXT:  %10 = BAddInst (:bits32) %7: bits32, 1: bits32
// CHECK-NEXT:  %11 = SLessInst (:boolean) %10: bits32, %2: bits32
// CHECK-NEXT:        CondBranchInst %11: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %13 = LoadFrameInst (:bits32) %0: environment, [%VS0.count]: bits32
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %13: bits32
// CHECK-NEXT:        ReturnInst %14: int32
// CHECK-NEXT:function_end

// CHECK:arrow add(x: int32): undefined [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %x: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:  %3 = LoadFrameInst (:bits32) %0: environment, [%VS0.count]: bits32
// CHECK-NEXT:  %4 = BAddInst (:bits32) %3: bits32, %2: bits32
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: bits32, [%VS0.count]: bits32
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
