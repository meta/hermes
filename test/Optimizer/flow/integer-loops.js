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

// The optimizer keeps the fields in registers.
class Point {
  x: i32;
  y: i32;
  constructor(x: i32, y: i32) {
    this.x = x;
    this.y = y;
  }
}
function fields(n: i32): i32 {
  'noinline';
  const p = new Point(0, 3);
  for (let i: i32 = 0; i < n; ++i) p.x += p.y;
  return p.x;
}

// The same for fields that are only known to be integers from what is stored.
class Numbers {
  x: number;
  constructor(x: number) {
    this.x = x;
  }
}
function inferredFields(n: i32): number {
  'noinline';
  const p = new Numbers(1);
  for (let i: i32 = 0; i < n; ++i) p.x = p.x ^ (p.x << 1);
  return p.x;
}

// The compiler does not know the arguments.
const values: any = JSON.parse('{"n": 5, "one": 1, "c": true}');
print(sum(values.n), sumUnsigned(values.n), xorshift(values.one, values.n));
print(hash(values.one, values.n), multiply(values.one, values.n));
print(select(values.c, values.one, values.n, values.n));
print(inlined(values.n, values.n), captured(values.n), fields(values.n));
print(inferredFields(values.n));
})();

// EXEC: 10 10 -1896278063
// EXEC-NEXT: 28660961 1388677043
// EXEC-NEXT: 5
// EXEC-NEXT: 1 10 15
// EXEC-NEXT: 51

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [Numbers: uninit|classConstructor(Numbers), ?Point.prototype: classInstance(), ?Numbers.prototype: classInstance()]

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       StoreFrameInst %0: environment, uninit: uninit, [%VS0.Numbers]: uninit|classConstructor(Numbers)
// CHECK-NEXT:  %2 = CreateFunctionInst (:function((int32) => int32)) empty: any, empty: any, %sum(): functionCode((int32) => int32)
// CHECK-NEXT:  %3 = CreateFunctionInst (:function((uint32) => uint32)) empty: any, empty: any, %sumUnsigned(): functionCode((uint32) => uint32)
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %xorshift(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %5 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %hash(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((boolean, int32, int32, int32) => int32)) empty: any, empty: any, %select(): functionCode((boolean, int32, int32, int32) => int32)
// CHECK-NEXT:  %7 = CreateFunctionInst (:function((uint32, uint32) => uint32)) empty: any, empty: any, %inlined(): functionCode((uint32, uint32) => uint32)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((int32, int32) => int32)) empty: any, empty: any, %multiply(): functionCode((int32, int32) => int32)
// CHECK-NEXT:  %9 = CreateFunctionInst (:function((int32) => int32)) empty: any, empty: any, %captured(): functionCode((int32) => int32)
// CHECK-NEXT:  %10 = CreateFunctionInst (:function((int32) => int32)) %0: environment, %VS0: any, %fields(): functionCode((int32) => int32)
// CHECK-NEXT:  %11 = CreateFunctionInst (:function((int32) => number)) %0: environment, %VS0: any, %inferredFields(): functionCode((int32) => number)
// CHECK-NEXT:  %12 = CreateFunctionInst (:classConstructor(Point)) empty: any, empty: any, %Point(): functionCode((this: classInstance(Point), int32, int32) => undefined)
// CHECK-NEXT:  %13 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %14 = UnionNarrowTrustedInst (:classInstance()) %13: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %14: classInstance(), [%VS0.?Point.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %14: classInstance(), %12: classConstructor(Point), "prototype": string
// CHECK-NEXT:  %17 = CreateFunctionInst (:classConstructor(Numbers)) empty: any, empty: any, %Numbers(): functionCode((this: classInstance(Numbers), number) => undefined)
// CHECK-NEXT:        StoreFrameInst %0: environment, %17: classConstructor(Numbers), [%VS0.Numbers]: uninit|classConstructor(Numbers)
// CHECK-NEXT:  %19 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %20 = UnionNarrowTrustedInst (:classInstance()) %19: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %20: classInstance(), [%VS0.?Numbers.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %20: classInstance(), %17: classConstructor(Numbers), "prototype": string
// CHECK-NEXT:  %23 = CallBuiltinInst (:any) [JSON.parse]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, "{\\\"n\\\": 5, \\\"one\\\": 1, \\\"c\\\": true}": string
// CHECK-NEXT:  %24 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %25 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %26 = CheckedTypeCastInst (:number) %25: any, type(number)
// CHECK-NEXT:  %27 = NumberToBitsInst (:bits32) %26: number
// CHECK-NEXT:  %28 = SBitsToNumberInst (:int32) %27: bits32
// CHECK-NEXT:  %29 = FNotEqualInst (:boolean) %28: int32, %26: number
// CHECK-NEXT:        CondBranchInst %29: boolean, %BB32, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %31 = CallInst [njsf] (:int32) %2: function((int32) => int32), %sum(): functionCode((int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %28: int32
// CHECK-NEXT:  %32 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %33 = CheckedTypeCastInst (:number) %32: any, type(number)
// CHECK-NEXT:  %34 = NumberToBitsInst (:bits32) %33: number
// CHECK-NEXT:  %35 = UBitsToNumberInst (:uint32) %34: bits32
// CHECK-NEXT:  %36 = FNotEqualInst (:boolean) %35: uint32, %33: number
// CHECK-NEXT:        CondBranchInst %36: boolean, %BB31, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %38 = CallInst [njsf] (:uint32) %3: function((uint32) => uint32), %sumUnsigned(): functionCode((uint32) => uint32), true: boolean, empty: any, undefined: undefined, 0: uint31, %35: uint32
// CHECK-NEXT:  %39 = LoadPropertyInst (:any) %23: any, "one": string
// CHECK-NEXT:  %40 = CheckedTypeCastInst (:number) %39: any, type(number)
// CHECK-NEXT:  %41 = NumberToBitsInst (:bits32) %40: number
// CHECK-NEXT:  %42 = SBitsToNumberInst (:int32) %41: bits32
// CHECK-NEXT:  %43 = FNotEqualInst (:boolean) %42: int32, %40: number
// CHECK-NEXT:        CondBranchInst %43: boolean, %BB30, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %45 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %46 = CheckedTypeCastInst (:number) %45: any, type(number)
// CHECK-NEXT:  %47 = NumberToBitsInst (:bits32) %46: number
// CHECK-NEXT:  %48 = SBitsToNumberInst (:int32) %47: bits32
// CHECK-NEXT:  %49 = FNotEqualInst (:boolean) %48: int32, %46: number
// CHECK-NEXT:        CondBranchInst %49: boolean, %BB29, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %51 = CallInst [njsf] (:int32) %4: function((int32, int32) => int32), %xorshift(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %42: int32, %48: int32
// CHECK-NEXT:  %52 = CallInst (:any) %24: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %31: int32, %38: uint32, %51: int32
// CHECK-NEXT:  %53 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %54 = LoadPropertyInst (:any) %23: any, "one": string
// CHECK-NEXT:  %55 = CheckedTypeCastInst (:number) %54: any, type(number)
// CHECK-NEXT:  %56 = NumberToBitsInst (:bits32) %55: number
// CHECK-NEXT:  %57 = SBitsToNumberInst (:int32) %56: bits32
// CHECK-NEXT:  %58 = FNotEqualInst (:boolean) %57: int32, %55: number
// CHECK-NEXT:        CondBranchInst %58: boolean, %BB28, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %60 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %61 = CheckedTypeCastInst (:number) %60: any, type(number)
// CHECK-NEXT:  %62 = NumberToBitsInst (:bits32) %61: number
// CHECK-NEXT:  %63 = SBitsToNumberInst (:int32) %62: bits32
// CHECK-NEXT:  %64 = FNotEqualInst (:boolean) %63: int32, %61: number
// CHECK-NEXT:        CondBranchInst %64: boolean, %BB27, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %66 = CallInst [njsf] (:int32) %5: function((int32, int32) => int32), %hash(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %57: int32, %63: int32
// CHECK-NEXT:  %67 = LoadPropertyInst (:any) %23: any, "one": string
// CHECK-NEXT:  %68 = CheckedTypeCastInst (:number) %67: any, type(number)
// CHECK-NEXT:  %69 = NumberToBitsInst (:bits32) %68: number
// CHECK-NEXT:  %70 = SBitsToNumberInst (:int32) %69: bits32
// CHECK-NEXT:  %71 = FNotEqualInst (:boolean) %70: int32, %68: number
// CHECK-NEXT:        CondBranchInst %71: boolean, %BB26, %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %73 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %74 = CheckedTypeCastInst (:number) %73: any, type(number)
// CHECK-NEXT:  %75 = NumberToBitsInst (:bits32) %74: number
// CHECK-NEXT:  %76 = SBitsToNumberInst (:int32) %75: bits32
// CHECK-NEXT:  %77 = FNotEqualInst (:boolean) %76: int32, %74: number
// CHECK-NEXT:        CondBranchInst %77: boolean, %BB25, %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %79 = CallInst [njsf] (:int32) %8: function((int32, int32) => int32), %multiply(): functionCode((int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %70: int32, %76: int32
// CHECK-NEXT:  %80 = CallInst (:any) %53: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %66: int32, %79: int32
// CHECK-NEXT:  %81 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %82 = LoadPropertyInst (:any) %23: any, "c": string
// CHECK-NEXT:  %83 = CheckedTypeCastInst (:boolean) %82: any, type(boolean)
// CHECK-NEXT:  %84 = LoadPropertyInst (:any) %23: any, "one": string
// CHECK-NEXT:  %85 = CheckedTypeCastInst (:number) %84: any, type(number)
// CHECK-NEXT:  %86 = NumberToBitsInst (:bits32) %85: number
// CHECK-NEXT:  %87 = SBitsToNumberInst (:int32) %86: bits32
// CHECK-NEXT:  %88 = FNotEqualInst (:boolean) %87: int32, %85: number
// CHECK-NEXT:        CondBranchInst %88: boolean, %BB24, %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %90 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %91 = CheckedTypeCastInst (:number) %90: any, type(number)
// CHECK-NEXT:  %92 = NumberToBitsInst (:bits32) %91: number
// CHECK-NEXT:  %93 = SBitsToNumberInst (:int32) %92: bits32
// CHECK-NEXT:  %94 = FNotEqualInst (:boolean) %93: int32, %91: number
// CHECK-NEXT:        CondBranchInst %94: boolean, %BB23, %BB10
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %96 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %97 = CheckedTypeCastInst (:number) %96: any, type(number)
// CHECK-NEXT:  %98 = NumberToBitsInst (:bits32) %97: number
// CHECK-NEXT:  %99 = SBitsToNumberInst (:int32) %98: bits32
// CHECK-NEXT:  %100 = FNotEqualInst (:boolean) %99: int32, %97: number
// CHECK-NEXT:         CondBranchInst %100: boolean, %BB22, %BB11
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  %102 = CallInst [njsf] (:int32) %6: function((boolean, int32, int32, int32) => int32), %select(): functionCode((boolean, int32, int32, int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %83: boolean, %87: int32, %93: int32, %99: int32
// CHECK-NEXT:  %103 = CallInst (:any) %81: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %102: int32
// CHECK-NEXT:  %104 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %105 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %106 = CheckedTypeCastInst (:number) %105: any, type(number)
// CHECK-NEXT:  %107 = NumberToBitsInst (:bits32) %106: number
// CHECK-NEXT:  %108 = UBitsToNumberInst (:uint32) %107: bits32
// CHECK-NEXT:  %109 = FNotEqualInst (:boolean) %108: uint32, %106: number
// CHECK-NEXT:         CondBranchInst %109: boolean, %BB21, %BB12
// CHECK-NEXT:%BB12:
// CHECK-NEXT:  %111 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %112 = CheckedTypeCastInst (:number) %111: any, type(number)
// CHECK-NEXT:  %113 = NumberToBitsInst (:bits32) %112: number
// CHECK-NEXT:  %114 = UBitsToNumberInst (:uint32) %113: bits32
// CHECK-NEXT:  %115 = FNotEqualInst (:boolean) %114: uint32, %112: number
// CHECK-NEXT:         CondBranchInst %115: boolean, %BB20, %BB13
// CHECK-NEXT:%BB13:
// CHECK-NEXT:  %117 = CallInst [njsf] (:uint32) %7: function((uint32, uint32) => uint32), %inlined(): functionCode((uint32, uint32) => uint32), true: boolean, empty: any, undefined: undefined, 0: uint31, %108: uint32, %114: uint32
// CHECK-NEXT:  %118 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %119 = CheckedTypeCastInst (:number) %118: any, type(number)
// CHECK-NEXT:  %120 = NumberToBitsInst (:bits32) %119: number
// CHECK-NEXT:  %121 = SBitsToNumberInst (:int32) %120: bits32
// CHECK-NEXT:  %122 = FNotEqualInst (:boolean) %121: int32, %119: number
// CHECK-NEXT:         CondBranchInst %122: boolean, %BB19, %BB14
// CHECK-NEXT:%BB14:
// CHECK-NEXT:  %124 = CallInst [njsf] (:int32) %9: function((int32) => int32), %captured(): functionCode((int32) => int32), true: boolean, empty: any, undefined: undefined, 0: uint31, %121: int32
// CHECK-NEXT:  %125 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %126 = CheckedTypeCastInst (:number) %125: any, type(number)
// CHECK-NEXT:  %127 = NumberToBitsInst (:bits32) %126: number
// CHECK-NEXT:  %128 = SBitsToNumberInst (:int32) %127: bits32
// CHECK-NEXT:  %129 = FNotEqualInst (:boolean) %128: int32, %126: number
// CHECK-NEXT:         CondBranchInst %129: boolean, %BB18, %BB15
// CHECK-NEXT:%BB15:
// CHECK-NEXT:  %131 = CallInst [njsf] (:int32) %10: function((int32) => int32), %fields(): functionCode((int32) => int32), true: boolean, %0: environment, undefined: undefined, 0: uint31, %128: int32
// CHECK-NEXT:  %132 = CallInst (:any) %104: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %117: uint32, %124: int32, %131: int32
// CHECK-NEXT:  %133 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %134 = LoadPropertyInst (:any) %23: any, "n": string
// CHECK-NEXT:  %135 = CheckedTypeCastInst (:number) %134: any, type(number)
// CHECK-NEXT:  %136 = NumberToBitsInst (:bits32) %135: number
// CHECK-NEXT:  %137 = SBitsToNumberInst (:int32) %136: bits32
// CHECK-NEXT:  %138 = FNotEqualInst (:boolean) %137: int32, %135: number
// CHECK-NEXT:         CondBranchInst %138: boolean, %BB17, %BB16
// CHECK-NEXT:%BB16:
// CHECK-NEXT:  %140 = CallInst [njsf] (:int32) %11: function((int32) => number), %inferredFields(): functionCode((int32) => number), true: boolean, %0: environment, undefined: undefined, 0: uint31, %137: int32
// CHECK-NEXT:  %141 = CallInst (:any) %133: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %140: int32
// CHECK-NEXT:         ReturnInst undefined: undefined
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
// CHECK-NEXT:%BB29:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB30:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB31:
// CHECK-NEXT:         ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB32:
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

// CHECK:scope %VS1 [count: bits32]

// CHECK:function captured(n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS1: any, empty: any
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:       StoreFrameInst %0: environment, 0: bits32, [%VS1.count]: bits32
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((int32) => undefined)) %0: environment, %VS1: any, %add(): functionCode((int32) => undefined)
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
// CHECK-NEXT:  %13 = LoadFrameInst (:bits32) %0: environment, [%VS1.count]: bits32
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %13: bits32
// CHECK-NEXT:        ReturnInst %14: int32
// CHECK-NEXT:function_end

// CHECK:function fields(n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %1 = NumberToBitsInst (:bits32) %0: int32
// CHECK-NEXT:  %2 = SLessInst (:boolean) 0: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %5 = PhiInst (:bits32) 0: bits32, %BB0, %7: bits32, %BB1
// CHECK-NEXT:  %6 = BAddInst (:bits32) %4: bits32, 3: bits32
// CHECK-NEXT:  %7 = BAddInst (:bits32) %5: bits32, 1: bits32
// CHECK-NEXT:  %8 = SLessInst (:boolean) %7: bits32, %1: bits32
// CHECK-NEXT:       CondBranchInst %8: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %10 = PhiInst (:bits32) 0: bits32, %BB0, %6: bits32, %BB1
// CHECK-NEXT:  %11 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:        ReturnInst %11: int32
// CHECK-NEXT:function_end

// CHECK:function inferredFields(n: int32): int32 [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:  %3 = LoadFrameInst (:uninit|classConstructor(Numbers)) %0: environment, [%VS0.Numbers]: uninit|classConstructor(Numbers)
// CHECK-NEXT:  %4 = ThrowIfInst (:classConstructor(Numbers)) %3: uninit|classConstructor(Numbers), type(uninit)
// CHECK-NEXT:  %5 = SLessInst (:boolean) 0: bits32, %2: bits32
// CHECK-NEXT:       CondBranchInst %5: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %7 = PhiInst (:bits32) 1: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %8 = PhiInst (:bits32) 0: bits32, %BB0, %11: bits32, %BB1
// CHECK-NEXT:  %9 = BShlInst (:bits32) %7: bits32, 1: bits32
// CHECK-NEXT:  %10 = BXorInst (:bits32) %7: bits32, %9: bits32
// CHECK-NEXT:  %11 = BAddInst (:bits32) %8: bits32, 1: bits32
// CHECK-NEXT:  %12 = SLessInst (:boolean) %11: bits32, %2: bits32
// CHECK-NEXT:        CondBranchInst %12: boolean, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %14 = PhiInst (:bits32) 1: bits32, %BB0, %10: bits32, %BB1
// CHECK-NEXT:  %15 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:        ReturnInst %15: int32
// CHECK-NEXT:function_end

// CHECK:base constructor Point(x: int32, y: int32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(Point)) %<this>: classInstance(Point)
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %x: int32
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %y: int32
// CHECK-NEXT:       PrStoreInst %1: int32, %0: classInstance(Point), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:       PrStoreInst %2: int32, %0: classInstance(Point), 1: uint31, "y": string, true: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:base constructor Numbers(x: number): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(Numbers)) %<this>: classInstance(Numbers)
// CHECK-NEXT:  %1 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       PrStoreInst %1: number, %0: classInstance(Numbers), 0: uint31, "x": string, true: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:arrow add(x: int32): undefined [allCallsitesKnownInStrictMode,typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadParamInst (:int32) %x: int32
// CHECK-NEXT:  %2 = NumberToBitsInst (:bits32) %1: int32
// CHECK-NEXT:  %3 = LoadFrameInst (:bits32) %0: environment, [%VS1.count]: bits32
// CHECK-NEXT:  %4 = BAddInst (:bits32) %3: bits32, %2: bits32
// CHECK-NEXT:       StoreFrameInst %0: environment, %4: bits32, [%VS1.count]: bits32
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
