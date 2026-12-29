/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// A cast to i32 or u32 converts the number and compares the result with it. A
// value of another type is checked before that.

'use strict';

(function () {

function explicitCasts(n: number, a: any, i: i32, u: u32): void {
  (n: i32);
  n as u32;
  (a: i32);
  // A cast between the two types tests the highest bit.
  (i: u32);
  (u: i32);
  // Nothing to check.
  (i: i32);
  (u: number);
}

// Nothing in a union is checked twice, and nothing that always fits.
function unions(n: number, a: any, m: ?number, x: ?u32): void {
  (n: ?i32);
  (a: u32 | string);
  (m: ?i32);
  (x: ?u32);
}

// A nullable raw integer, plain or from a call, is only checked for null.
function nullable(x: ?u32, f: () => ?u32): void {
  let u: u32 = x;
  u = f();
  let n: number = x;
}

// Number literals are converted, and not checked.
const five = 5;
function literals(c: boolean): void {
  let i: i32 = -0;
  i = five;
  i = c ? 1 : -1;
  let u: ?u32 = 4294967295;
  u = c ? 5 : null;
  u = null;
}

// An object with an indexer can have a value of any type.
function indexers(
  o: {[string]: i32},
  p: {[string]: u32 | string},
  q: {[string]: number | string},
): void {
  let i: i32 = o.x;
  let n: number = o.x;
  let u: any = p['x'];
  let s: any = q.x;
}
function indexerPatterns(
  o: {[string]: i32},
  p: {[string]: u32 | string},
): void {
  const {a, b = 7} = o;
  const {c} = p;
}

// A type parameter can be an integer type next to another number type. The
// union is a number then, and its values are not checked.
function apply<T>(x: T, f: () => T | u32): void {}
function inferred(a: any): void {
  apply((1: i32), () => a);
  apply(1.5, () => a);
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

// CHECK:scope %VS2 [explicitCasts: function((number, any=, int32, uint32) => undefined), unions: function((number, any=, undefined|null|number=, undefined|null|uint32=) => undefined), nullable: function((undefined|null|uint32=, function(() => undefined|null|uint32)) => undefined), five: number, literals: function((boolean) => undefined), indexers: function((object, object, object) => undefined), indexerPatterns: function((object, object) => undefined), inferred: function((any=) => undefined), apply: function((int32, function(() => number)) => undefined), apply#1: function((number, function(() => number)) => undefined)]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 5: uint31, [%VS2.five]: number
// CHECK-NEXT:  %3 = CreateFunctionInst (:function((number, any=, int32, uint32) => undefined)) %1: environment, %VS2: any, %explicitCasts(): functionCode((number, any=, int32, uint32) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: function((number, any=, int32, uint32) => undefined), [%VS2.explicitCasts]: function((number, any=, int32, uint32) => undefined)
// CHECK-NEXT:  %5 = CreateFunctionInst (:function((number, any=, undefined|null|number=, undefined|null|uint32=) => undefined)) %1: environment, %VS2: any, %unions(): functionCode((number, any=, undefined|null|number=, undefined|null|uint32=) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: function((number, any=, undefined|null|number=, undefined|null|uint32=) => undefined), [%VS2.unions]: function((number, any=, undefined|null|number=, undefined|null|uint32=) => undefined)
// CHECK-NEXT:  %7 = CreateFunctionInst (:function((undefined|null|uint32=, function(() => undefined|null|uint32)) => undefined)) %1: environment, %VS2: any, %nullable(): functionCode((undefined|null|uint32=, function(() => undefined|null|uint32)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: function((undefined|null|uint32=, function(() => undefined|null|uint32)) => undefined), [%VS2.nullable]: function((undefined|null|uint32=, function(() => undefined|null|uint32)) => undefined)
// CHECK-NEXT:  %9 = CreateFunctionInst (:function((boolean) => undefined)) %1: environment, %VS2: any, %literals(): functionCode((boolean) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: function((boolean) => undefined), [%VS2.literals]: function((boolean) => undefined)
// CHECK-NEXT:  %11 = CreateFunctionInst (:function((object, object, object) => undefined)) %1: environment, %VS2: any, %indexers(): functionCode((object, object, object) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: function((object, object, object) => undefined), [%VS2.indexers]: function((object, object, object) => undefined)
// CHECK-NEXT:  %13 = CreateFunctionInst (:function((object, object) => undefined)) %1: environment, %VS2: any, %indexerPatterns(): functionCode((object, object) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: function((object, object) => undefined), [%VS2.indexerPatterns]: function((object, object) => undefined)
// CHECK-NEXT:  %15 = CreateFunctionInst (:function((any=) => undefined)) %1: environment, %VS2: any, %inferred(): functionCode((any=) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: function((any=) => undefined), [%VS2.inferred]: function((any=) => undefined)
// CHECK-NEXT:  %17 = CreateFunctionInst (:function((int32, function(() => number)) => undefined)) %1: environment, %VS2: any, %apply(): functionCode((int32, function(() => number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %17: function((int32, function(() => number)) => undefined), [%VS2.apply]: function((int32, function(() => number)) => undefined)
// CHECK-NEXT:  %19 = CreateFunctionInst (:function((number, function(() => number)) => undefined)) %1: environment, %VS2: any, %"apply 1#"(): functionCode((number, function(() => number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: function((number, function(() => number)) => undefined), [%VS2.apply#1]: function((number, function(() => number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, 5: uint31, [%VS2.five]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [n: number, a: any, i: bits32, u: bits32]

// CHECK:function explicitCasts(n: number, a: any, i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS3.n]: number
// CHECK-NEXT:  %4 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: any, [%VS3.a]: any
// CHECK-NEXT:  %6 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %7 = NumberToBitsInst (:bits32) %6: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %9 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %10 = NumberToBitsInst (:bits32) %9: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: bits32, [%VS3.u]: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:number) %1: environment, [%VS3.n]: number
// CHECK-NEXT:  %13 = NumberToBitsInst (:bits32) %12: number
// CHECK-NEXT:  %14 = SBitsToNumberInst (:int32) %13: bits32
// CHECK-NEXT:  %15 = FNotEqualInst (:boolean) %14: int32, %12: number
// CHECK-NEXT:        CondBranchInst %15: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %18 = LoadFrameInst (:number) %1: environment, [%VS3.n]: number
// CHECK-NEXT:  %19 = NumberToBitsInst (:bits32) %18: number
// CHECK-NEXT:  %20 = UBitsToNumberInst (:uint32) %19: bits32
// CHECK-NEXT:  %21 = FNotEqualInst (:boolean) %20: uint32, %18: number
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %24 = LoadFrameInst (:any) %1: environment, [%VS3.a]: any
// CHECK-NEXT:  %25 = CheckedTypeCastInst (:number) %24: any, type(number)
// CHECK-NEXT:  %26 = NumberToBitsInst (:bits32) %25: number
// CHECK-NEXT:  %27 = SBitsToNumberInst (:int32) %26: bits32
// CHECK-NEXT:  %28 = FNotEqualInst (:boolean) %27: int32, %25: number
// CHECK-NEXT:        CondBranchInst %28: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %31 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %32 = SLessInst (:boolean) %31: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %32: boolean, %BB7, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %35 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %36 = SLessInst (:boolean) %35: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %36: boolean, %BB9, %BB10
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  %39 = LoadFrameInst (:bits32) %1: environment, [%VS3.i]: bits32
// CHECK-NEXT:  %40 = LoadFrameInst (:bits32) %1: environment, [%VS3.u]: bits32
// CHECK-NEXT:  %41 = UBitsToNumberInst (:uint32) %40: bits32
// CHECK-NEXT:  %42 = CheckedTypeCastInst (:number) %41: uint32, type(number)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [n: number, a: any, m: undefined|null|number, x: undefined|null|bits32]

// CHECK:function unions(n: number, a: any, m: undefined|null|number, x: undefined|null|uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS4.n]: number
// CHECK-NEXT:  %4 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: any, [%VS4.a]: any
// CHECK-NEXT:  %6 = LoadParamInst (:undefined|null|number) %m: undefined|null|number
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: undefined|null|number, [%VS4.m]: undefined|null|number
// CHECK-NEXT:  %8 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %9 = NumberToBitsInst (:undefined|null|bits32) %8: undefined|null|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: undefined|null|bits32, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:  %11 = LoadFrameInst (:number) %1: environment, [%VS4.n]: number
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: number
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:  %14 = FNotEqualInst (:boolean) %13: int32, %11: number
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %17 = LoadFrameInst (:any) %1: environment, [%VS4.a]: any
// CHECK-NEXT:  %18 = CheckedTypeCastInst (:string|number) %17: any, type(string|number)
// CHECK-NEXT:  %19 = NumberToBitsInst (:string|bits32) %18: string|number
// CHECK-NEXT:  %20 = UBitsToNumberInst (:string|uint32) %19: string|bits32
// CHECK-NEXT:  %21 = BinaryStrictlyNotEqualInst (:boolean) %20: string|uint32, %18: string|number
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %24 = LoadFrameInst (:undefined|null|number) %1: environment, [%VS4.m]: undefined|null|number
// CHECK-NEXT:  %25 = NumberToBitsInst (:undefined|null|bits32) %24: undefined|null|number
// CHECK-NEXT:  %26 = SBitsToNumberInst (:undefined|null|int32) %25: undefined|null|bits32
// CHECK-NEXT:  %27 = BinaryStrictlyNotEqualInst (:boolean) %26: undefined|null|int32, %24: undefined|null|number
// CHECK-NEXT:        CondBranchInst %27: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %30 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS4.x]: undefined|null|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [x: undefined|null|bits32, f: function(() => undefined|null|uint32), u: bits32, n: number]

// CHECK:function nullable(x: undefined|null|uint32, f: function(() => undefined|null|uint32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:undefined|null|uint32) %x: undefined|null|uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:undefined|null|bits32) %2: undefined|null|uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: undefined|null|bits32, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %5 = LoadParamInst (:function(() => undefined|null|uint32)) %f: function(() => undefined|null|uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: function(() => undefined|null|uint32), [%VS5.f]: function(() => undefined|null|uint32)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS5.u]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS5.n]: number
// CHECK-NEXT:  %9 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %10 = CheckedTypeCastInst (:bits32) %9: undefined|null|bits32, type(bits32)
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: bits32, [%VS5.u]: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:function(() => undefined|null|uint32)) %1: environment, [%VS5.f]: function(() => undefined|null|uint32)
// CHECK-NEXT:  %13 = CallInst [njsf] (:undefined|null|uint32) %12: function(() => undefined|null|uint32), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %14 = NumberToBitsInst (:undefined|null|bits32) %13: undefined|null|uint32
// CHECK-NEXT:  %15 = CheckedTypeCastInst (:bits32) %14: undefined|null|bits32, type(bits32)
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS5.u]: bits32
// CHECK-NEXT:  %17 = LoadFrameInst (:undefined|null|bits32) %1: environment, [%VS5.x]: undefined|null|bits32
// CHECK-NEXT:  %18 = UBitsToNumberInst (:undefined|null|uint32) %17: undefined|null|bits32
// CHECK-NEXT:  %19 = CheckedTypeCastInst (:number) %18: undefined|null|uint32, type(number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %19: number, [%VS5.n]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [c: boolean, i: bits32, u: undefined|null|bits32]

// CHECK:function literals(c: boolean): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:boolean) %c: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: boolean, [%VS6.c]: boolean
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS6.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS6.u]: undefined|null|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS6.i]: bits32
// CHECK-NEXT:  %7 = LoadFrameInst (:number) %0: environment, [%VS2.five]: number
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: number
// CHECK-NEXT:  %9 = SBitsToNumberInst (:int32) %8: bits32
// CHECK-NEXT:  %10 = FNotEqualInst (:boolean) %9: int32, %7: number
// CHECK-NEXT:        CondBranchInst %10: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %8: bits32, [%VS6.i]: bits32
// CHECK-NEXT:  %14 = LoadFrameInst (:boolean) %1: environment, [%VS6.c]: boolean
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB4, %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        BranchInst %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %18 = PhiInst (:bits32) 1: bits32, %BB4, -1: bits32, %BB3
// CHECK-NEXT:        StoreFrameInst %1: environment, %18: bits32, [%VS6.i]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, -1: bits32, [%VS6.u]: undefined|null|bits32
// CHECK-NEXT:  %21 = LoadFrameInst (:boolean) %1: environment, [%VS6.c]: boolean
// CHECK-NEXT:        CondBranchInst %21: boolean, %BB7, %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:        BranchInst %BB8
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %25 = PhiInst (:null|bits32) 5: bits32, %BB7, null: null, %BB6
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: null|bits32, [%VS6.u]: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, null: null, [%VS6.u]: undefined|null|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [o: object, p: object, q: object, i: bits32, n: number, u: any, s: any]

// CHECK:function indexers(o: object, p: object, q: object): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:object) %o: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: object, [%VS7.o]: object
// CHECK-NEXT:  %4 = LoadParamInst (:object) %p: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: object, [%VS7.p]: object
// CHECK-NEXT:  %6 = LoadParamInst (:object) %q: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: object, [%VS7.q]: object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS7.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS7.n]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS7.u]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, undefined: undefined, [%VS7.s]: any
// CHECK-NEXT:  %12 = LoadFrameInst (:object) %1: environment, [%VS7.o]: object
// CHECK-NEXT:  %13 = LoadPropertyInst (:any) %12: object, "x": string
// CHECK-NEXT:  %14 = CheckedTypeCastInst (:number) %13: any, type(number)
// CHECK-NEXT:  %15 = NumberToBitsInst (:bits32) %14: number
// CHECK-NEXT:  %16 = SBitsToNumberInst (:int32) %15: bits32
// CHECK-NEXT:  %17 = FNotEqualInst (:boolean) %16: int32, %14: number
// CHECK-NEXT:        CondBranchInst %17: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS7.i]: bits32
// CHECK-NEXT:  %21 = LoadFrameInst (:object) %1: environment, [%VS7.o]: object
// CHECK-NEXT:  %22 = LoadPropertyInst (:any) %21: object, "x": string
// CHECK-NEXT:  %23 = CheckedTypeCastInst (:number) %22: any, type(number)
// CHECK-NEXT:  %24 = NumberToBitsInst (:bits32) %23: number
// CHECK-NEXT:  %25 = SBitsToNumberInst (:int32) %24: bits32
// CHECK-NEXT:  %26 = FNotEqualInst (:boolean) %25: int32, %23: number
// CHECK-NEXT:        CondBranchInst %26: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: int32, [%VS7.n]: number
// CHECK-NEXT:  %30 = LoadFrameInst (:object) %1: environment, [%VS7.p]: object
// CHECK-NEXT:  %31 = LoadPropertyInst (:any) %30: object, "x": string
// CHECK-NEXT:  %32 = CheckedTypeCastInst (:string|number) %31: any, type(string|number)
// CHECK-NEXT:  %33 = NumberToBitsInst (:string|bits32) %32: string|number
// CHECK-NEXT:  %34 = UBitsToNumberInst (:string|uint32) %33: string|bits32
// CHECK-NEXT:  %35 = BinaryStrictlyNotEqualInst (:boolean) %34: string|uint32, %32: string|number
// CHECK-NEXT:        CondBranchInst %35: boolean, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:        StoreFrameInst %1: environment, %34: string|uint32, [%VS7.u]: any
// CHECK-NEXT:  %39 = LoadFrameInst (:object) %1: environment, [%VS7.q]: object
// CHECK-NEXT:  %40 = LoadPropertyInst (:any) %39: object, "x": string
// CHECK-NEXT:  %41 = CheckedTypeCastInst (:string|number) %40: any, type(string|number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %41: string|number, [%VS7.s]: any
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [o: object, p: object, a: bits32, b: bits32, c: string|bits32]

// CHECK:function indexerPatterns(o: object, p: object): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:object) %o: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: object, [%VS8.o]: object
// CHECK-NEXT:  %4 = LoadParamInst (:object) %p: object
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: object, [%VS8.p]: object
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS8.a]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS8.b]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS8.c]: string|bits32
// CHECK-NEXT:  %9 = LoadFrameInst (:object) %1: environment, [%VS8.o]: object
// CHECK-NEXT:  %10 = LoadPropertyInst (:any) %9: object, "a": string
// CHECK-NEXT:  %11 = CheckedTypeCastInst (:number) %10: any, type(number)
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: number
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:  %14 = FNotEqualInst (:boolean) %13: int32, %11: number
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS8.a]: bits32
// CHECK-NEXT:  %18 = LoadPropertyInst (:any) %9: object, "b": string
// CHECK-NEXT:  %19 = CheckedTypeCastInst (:undefined|number) %18: any, type(undefined|number)
// CHECK-NEXT:  %20 = NumberToBitsInst (:undefined|bits32) %19: undefined|number
// CHECK-NEXT:  %21 = SBitsToNumberInst (:undefined|int32) %20: undefined|bits32
// CHECK-NEXT:  %22 = BinaryStrictlyNotEqualInst (:boolean) %21: undefined|int32, %19: undefined|number
// CHECK-NEXT:        CondBranchInst %22: boolean, %BB3, %BB4
// CHECK-NEXT:%BB3:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %25 = BinaryStrictlyNotEqualInst (:any) %21: undefined|int32, undefined: undefined
// CHECK-NEXT:        CondBranchInst %25: any, %BB5, %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  %27 = UnionNarrowTrustedInst (:int32) %21: undefined|int32
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:%BB6:
// CHECK-NEXT:        BranchInst %BB7
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %30 = PhiInst (:int32) %27: int32, %BB5, 7: uint31, %BB6
// CHECK-NEXT:  %31 = NumberToBitsInst (:bits32) %30: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %31: bits32, [%VS8.b]: bits32
// CHECK-NEXT:  %33 = LoadFrameInst (:object) %1: environment, [%VS8.p]: object
// CHECK-NEXT:  %34 = LoadPropertyInst (:any) %33: object, "c": string
// CHECK-NEXT:  %35 = CheckedTypeCastInst (:string|number) %34: any, type(string|number)
// CHECK-NEXT:  %36 = NumberToBitsInst (:string|bits32) %35: string|number
// CHECK-NEXT:  %37 = UBitsToNumberInst (:string|uint32) %36: string|bits32
// CHECK-NEXT:  %38 = BinaryStrictlyNotEqualInst (:boolean) %37: string|uint32, %35: string|number
// CHECK-NEXT:        CondBranchInst %38: boolean, %BB8, %BB9
// CHECK-NEXT:%BB8:
// CHECK-NEXT:        ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB9:
// CHECK-NEXT:        StoreFrameInst %1: environment, %36: string|bits32, [%VS8.c]: string|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS9 [?anon_0_this: any, ?anon_1_new.target: undefined|object, a: any]

// CHECK:function inferred(a: any): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS9: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: any, [%VS9.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS9.?anon_1_new.target]: undefined|object
// CHECK-NEXT:  %6 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %2: environment, %6: any, [%VS9.a]: any
// CHECK-NEXT:  %8 = LoadFrameInst (:function((int32, function(() => number)) => undefined)) %1: environment, [%VS2.apply]: function((int32, function(() => number)) => undefined)
// CHECK-NEXT:  %9 = CreateFunctionInst (:function(() => number)) %2: environment, %VS9: any, %" 2#"(): functionCode(() => number)
// CHECK-NEXT:  %10 = CallInst [njsf] (:undefined) %8: function((int32, function(() => number)) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: uint31, %9: function(() => number)
// CHECK-NEXT:  %11 = LoadFrameInst (:function((number, function(() => number)) => undefined)) %1: environment, [%VS2.apply#1]: function((number, function(() => number)) => undefined)
// CHECK-NEXT:  %12 = CreateFunctionInst (:function(() => number)) %2: environment, %VS9: any, %" 3#"(): functionCode(() => number)
// CHECK-NEXT:  %13 = CallInst [njsf] (:undefined) %11: function((number, function(() => number)) => undefined), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1.5: number, %12: function(() => number)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS10 [x: bits32, f: function(() => number)]

// CHECK:function apply(x: int32, f: function(() => number)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS10: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %x: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS10.x]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:function(() => number)) %f: function(() => number)
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: function(() => number), [%VS10.f]: function(() => number)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS11 [x: number, f: function(() => number)]

// CHECK:function "apply 1#"(x: number, f: function(() => number)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS11: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS11.x]: number
// CHECK-NEXT:  %4 = LoadParamInst (:function(() => number)) %f: function(() => number)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function(() => number), [%VS11.f]: function(() => number)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS12 []

// CHECK:arrow " 2#"(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS9: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS12: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:any) %0: environment, [%VS9.a]: any
// CHECK-NEXT:  %3 = CheckedTypeCastInst (:number) %2: any, type(number)
// CHECK-NEXT:       ReturnInst %3: number
// CHECK-NEXT:function_end

// CHECK:scope %VS13 []

// CHECK:arrow " 3#"(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS9: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS13: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:any) %0: environment, [%VS9.a]: any
// CHECK-NEXT:  %3 = CheckedTypeCastInst (:number) %2: any, type(number)
// CHECK-NEXT:       ReturnInst %3: number
// CHECK-NEXT:function_end
