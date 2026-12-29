/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -Xes6-block-scoping -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Variables of type i32 and u32, and of unions with them, hold raw integers.
// Parameters, arguments, results, fields and elements, and places of type
// number and any, hold numbers.

'use strict';

(function () {

// A parameter is converted once, after its default value is chosen.
function params(i: i32, u: u32, n: ?i32, s: u32 | string, o?: u32): void {}
function defaults(i: i32 = -5, n: ?u32 = 5, j: i32 = i): void {}
function patterns([a, b]: [i32, ?u32], {x, y = 7}: {x: u32, y: i32 | void}): void {}

// A result is a number, and an argument too.
function result(i: i32): i32 {
  return i;
}
function negativeZero(): ?u32 {
  return -0;
}
function calls(u: u32): void {
  u = u;
  let i: i32 = result(-0);
  const n: number = result(i);
}

// The value of an unassigned variable is a raw 0 where it is 0 for a number.
function unassigned(): void {
  let i: i32;
  let n: ?i32;
  let s: string | u32;
  let o: i32 | {x: i32};
  let z = i;
}

// A store converts the value to the form of its place, and the value of the
// assignment is generated once.
function stores(i: i32, n: number, a: any, o: {i: i32, n: number}): void {
  let j: i32 = n = i;
  o.i = j = o.n = i;
  a = j = o.i;
  n = j = 5;
  j = -0;
}

// The variables of the loop are copied as they are.
function loop(n: i32): void {
  for (let i: i32 = 0; n; n = 0) (): i32 => i;
}

// Captured variables are raw too. In a function that comes before their
// declaration, the types of the identifiers are not known. A store checks the
// value there.
let get = (): any => captured;
let set = (n: number): void => { captured = n; };
let captured = result(1);
let update = (i: i32): i32 => captured = i;

// A static field is a variable.
class C {
  static i: i32 = 3;
  static n: ?u32;
  static set(i: i32): i32 {
    C.n = 7;
    return C.i = i;
  }
}
class D extends C {
  static get(): i32 {
    return super.i;
  }
}

// A field is not.
class F {
  i: i32 = -0;
  constructor(i: i32) {
    this.i = i;
  }
}

// If a parameter has a default value, a var with its name is another variable,
// which starts with the value of the parameter.
function varOfParameter(i: i32 = 5, u: u32 = 6): any {
  var i: i32;
  var u: ?u32;
  return i;
}

// A variable of a union with another number type is not raw.
function numbers(a: any | i32, c: u32 | c_ptr, i: i32, u: u32): void {
  a = i;
  c = u;
}

function *generator(u: u32): any {
  let v: u32 = u;
  yield v;
  return v;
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

// CHECK:scope %VS2 [?anon_0_this: any, ?anon_1_new.target: undefined|object, params: function((int32, uint32, undefined|null|int32=, string|uint32, uint32=) => undefined), defaults: function((int32=, undefined|null|uint32=, int32=) => undefined), patterns: function((tuple(int32, undefined|null|uint32), exactObject(x: uint32, y: undefined|int32)) => undefined), result: function((int32) => int32), negativeZero: function(() => undefined|null|uint32), calls: function((uint32) => undefined), unassigned: function(() => undefined), stores: function((int32, number, any=, exactObject(i: int32, n: number)) => undefined), loop: function((int32) => undefined), get: uninit|function(() => any), set: uninit|function((number) => undefined), captured: bits32, update: uninit|function((int32) => int32), C: uninit|classConstructor(C), i: bits32, n: undefined|null|bits32, set#1: uninit|object, D: uninit|classConstructor(D), get#1: uninit|object, F: uninit|classConstructor(F), varOfParameter: function((int32=, uint32=) => any), numbers: function((any=, number, int32, uint32) => undefined), generator: function(generator (uint32) => object), ?C.prototype: classInstance(), ?D.prototype: classInstance(), <fieldInitFuncVar:F>: object, ?F.prototype: classInstance()]

// CHECK:function " 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS2: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: any, [%VS2.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS2.?anon_1_new.target]: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, uninit: uninit, [%VS2.get]: uninit|function(() => any)
// CHECK-NEXT:       StoreFrameInst %2: environment, uninit: uninit, [%VS2.set]: uninit|function((number) => undefined)
// CHECK-NEXT:       StoreFrameInst %2: environment, 0: bits32, [%VS2.captured]: bits32
// CHECK-NEXT:       StoreFrameInst %2: environment, uninit: uninit, [%VS2.update]: uninit|function((int32) => int32)
// CHECK-NEXT:        StoreFrameInst %2: environment, uninit: uninit, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:        StoreFrameInst %2: environment, 0: bits32, [%VS2.i]: bits32
// CHECK-NEXT:        StoreFrameInst %2: environment, undefined: undefined, [%VS2.n]: undefined|null|bits32
// CHECK-NEXT:        StoreFrameInst %2: environment, uninit: uninit, [%VS2.set#1]: uninit|object
// CHECK-NEXT:        StoreFrameInst %2: environment, uninit: uninit, [%VS2.D]: uninit|classConstructor(D)
// CHECK-NEXT:        StoreFrameInst %2: environment, uninit: uninit, [%VS2.get#1]: uninit|object
// CHECK-NEXT:        StoreFrameInst %2: environment, uninit: uninit, [%VS2.F]: uninit|classConstructor(F)
// CHECK-NEXT:  %17 = CreateFunctionInst (:function((int32, uint32, undefined|null|int32=, string|uint32, uint32=) => undefined)) %2: environment, %VS2: any, %params(): functionCode((int32, uint32, undefined|null|int32=, string|uint32, uint32=) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %17: function((int32, uint32, undefined|null|int32=, string|uint32, uint32=) => undefined), [%VS2.params]: function((int32, uint32, undefined|null|int32=, string|uint32, uint32=) => undefined)
// CHECK-NEXT:  %19 = CreateFunctionInst (:function((int32=, undefined|null|uint32=, int32=) => undefined)) %2: environment, %VS2: any, %defaults(): functionCode((int32=, undefined|null|uint32=, int32=) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %19: function((int32=, undefined|null|uint32=, int32=) => undefined), [%VS2.defaults]: function((int32=, undefined|null|uint32=, int32=) => undefined)
// CHECK-NEXT:  %21 = CreateFunctionInst (:function((tuple(int32, undefined|null|uint32), exactObject(x: uint32, y: undefined|int32)) => undefined)) %2: environment, %VS2: any, %patterns(): functionCode((tuple(int32, undefined|null|uint32), exactObject(x: uint32, y: undefined|int32)) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %21: function((tuple(int32, undefined|null|uint32), exactObject(x: uint32, y: undefined|int32)) => undefined), [%VS2.patterns]: function((tuple(int32, undefined|null|uint32), exactObject(x: uint32, y: undefined|int32)) => undefined)
// CHECK-NEXT:  %23 = CreateFunctionInst (:function((int32) => int32)) %2: environment, %VS2: any, %result(): functionCode((int32) => int32)
// CHECK-NEXT:        StoreFrameInst %2: environment, %23: function((int32) => int32), [%VS2.result]: function((int32) => int32)
// CHECK-NEXT:  %25 = CreateFunctionInst (:function(() => undefined|null|uint32)) %2: environment, %VS2: any, %negativeZero(): functionCode(() => undefined|null|uint32)
// CHECK-NEXT:        StoreFrameInst %2: environment, %25: function(() => undefined|null|uint32), [%VS2.negativeZero]: function(() => undefined|null|uint32)
// CHECK-NEXT:  %27 = CreateFunctionInst (:function((uint32) => undefined)) %2: environment, %VS2: any, %calls(): functionCode((uint32) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %27: function((uint32) => undefined), [%VS2.calls]: function((uint32) => undefined)
// CHECK-NEXT:  %29 = CreateFunctionInst (:function(() => undefined)) %2: environment, %VS2: any, %unassigned(): functionCode(() => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %29: function(() => undefined), [%VS2.unassigned]: function(() => undefined)
// CHECK-NEXT:  %31 = CreateFunctionInst (:function((int32, number, any=, exactObject(i: int32, n: number)) => undefined)) %2: environment, %VS2: any, %stores(): functionCode((int32, number, any=, exactObject(i: int32, n: number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %31: function((int32, number, any=, exactObject(i: int32, n: number)) => undefined), [%VS2.stores]: function((int32, number, any=, exactObject(i: int32, n: number)) => undefined)
// CHECK-NEXT:  %33 = CreateFunctionInst (:function((int32) => undefined)) %2: environment, %VS2: any, %loop(): functionCode((int32) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %33: function((int32) => undefined), [%VS2.loop]: function((int32) => undefined)
// CHECK-NEXT:  %35 = CreateFunctionInst (:function((int32=, uint32=) => any)) %2: environment, %VS2: any, %varOfParameter(): functionCode((int32=, uint32=) => any)
// CHECK-NEXT:        StoreFrameInst %2: environment, %35: function((int32=, uint32=) => any), [%VS2.varOfParameter]: function((int32=, uint32=) => any)
// CHECK-NEXT:  %37 = CreateFunctionInst (:function((any=, number, int32, uint32) => undefined)) %2: environment, %VS2: any, %numbers(): functionCode((any=, number, int32, uint32) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %37: function((any=, number, int32, uint32) => undefined), [%VS2.numbers]: function((any=, number, int32, uint32) => undefined)
// CHECK-NEXT:  %39 = CreateFunctionInst (:function(generator (uint32) => object)) %2: environment, %VS2: any, %generator(): functionCode(generator (uint32) => object)
// CHECK-NEXT:        StoreFrameInst %2: environment, %39: function(generator (uint32) => object), [%VS2.generator]: function(generator (uint32) => object)
// CHECK-NEXT:  %41 = CreateFunctionInst (:function(() => any)) %2: environment, %VS2: any, %get(): functionCode(() => any)
// CHECK-NEXT:        StoreFrameInst %2: environment, %41: function(() => any), [%VS2.get]: uninit|function(() => any)
// CHECK-NEXT:  %43 = CreateFunctionInst (:function((number) => undefined)) %2: environment, %VS2: any, %set(): functionCode((number) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %43: function((number) => undefined), [%VS2.set]: uninit|function((number) => undefined)
// CHECK-NEXT:  %45 = LoadFrameInst (:function((int32) => int32)) %2: environment, [%VS2.result]: function((int32) => int32)
// CHECK-NEXT:  %46 = CallInst [njsf] (:int32) %45: function((int32) => int32), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: uint31
// CHECK-NEXT:  %47 = NumberToBitsInst (:bits32) %46: int32
// CHECK-NEXT:        StoreFrameInst %2: environment, %47: bits32, [%VS2.captured]: bits32
// CHECK-NEXT:  %49 = CreateFunctionInst (:function((int32) => int32)) %2: environment, %VS2: any, %update(): functionCode((int32) => int32)
// CHECK-NEXT:        StoreFrameInst %2: environment, %49: function((int32) => int32), [%VS2.update]: uninit|function((int32) => int32)
// CHECK-NEXT:  %51 = CreateFunctionInst (:function((this: classConstructor(C), int32) => int32)) %2: environment, %VS2: any, %"set 1#"(): functionCode((this: classConstructor(C), int32) => int32)
// CHECK-NEXT:        StoreFrameInst %2: environment, %51: function((this: classConstructor(C), int32) => int32), [%VS2.set#1]: uninit|object
// CHECK-NEXT:  %53 = CreateFunctionInst (:classConstructor(C)) %2: environment, %VS2: any, %C(): functionCode((this: classInstance(C)) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %53: classConstructor(C), [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %55 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %56 = UnionNarrowTrustedInst (:classInstance()) %55: object
// CHECK-NEXT:        StoreFrameInst %2: environment, %56: classInstance(), [%VS2.?C.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %56: classInstance(), %53: classConstructor(C), "prototype": string
// CHECK-NEXT:  %59 = CreateFunctionInst (:function((this: classConstructor(C)) => undefined)) %2: environment, %VS2: any, %<static_elements_initializer:C>(): functionCode((this: classConstructor(C)) => undefined)
// CHECK-NEXT:  %60 = CallInst (:undefined) %59: function((this: classConstructor(C)) => undefined), %<static_elements_initializer:C>(): functionCode((this: classConstructor(C)) => undefined), true: boolean, %2: environment, undefined: undefined, %53: classConstructor(C)
// CHECK-NEXT:  %61 = LoadFrameInst (:uninit|classConstructor(C)) %2: environment, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %62 = ThrowIfInst (:classConstructor(C)) %61: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %63 = CreateFunctionInst (:function((this: classConstructor(D)) => int32)) %2: environment, %VS2: any, %"get 1#"(): functionCode((this: classConstructor(D)) => int32)
// CHECK-NEXT:        StoreFrameInst %2: environment, %63: function((this: classConstructor(D)) => int32), [%VS2.get#1]: uninit|object
// CHECK-NEXT:  %65 = CreateFunctionInst (:classConstructor(D)) %2: environment, %VS2: any, %D(): functionCode((this: classInstance(D)) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %65: classConstructor(D), [%VS2.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %67 = LoadFrameInst (:classInstance()) %2: environment, [%VS2.?C.prototype]: classInstance()
// CHECK-NEXT:  %68 = UnionNarrowTrustedInst (:object) %67: classInstance()
// CHECK-NEXT:  %69 = AllocTypedNonEnumObjectInst (:object) %68: object
// CHECK-NEXT:  %70 = UnionNarrowTrustedInst (:classInstance()) %69: object
// CHECK-NEXT:        StoreFrameInst %2: environment, %70: classInstance(), [%VS2.?D.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %70: classInstance(), %65: classConstructor(D), "prototype": string
// CHECK-NEXT:  %73 = CreateFunctionInst (:function((this: classInstance(F)) => undefined)) %2: environment, %VS2: any, %<instance_members_initializer:F>(): functionCode((this: classInstance(F)) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %73: function((this: classInstance(F)) => undefined), [%VS2.<fieldInitFuncVar:F>]: object
// CHECK-NEXT:  %75 = CreateFunctionInst (:classConstructor(F)) %2: environment, %VS2: any, %F(): functionCode((this: classInstance(F), int32) => undefined)
// CHECK-NEXT:        StoreFrameInst %2: environment, %75: classConstructor(F), [%VS2.F]: uninit|classConstructor(F)
// CHECK-NEXT:  %77 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %78 = UnionNarrowTrustedInst (:classInstance()) %77: object
// CHECK-NEXT:        StoreFrameInst %2: environment, %78: classInstance(), [%VS2.?F.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %78: classInstance(), %75: classConstructor(F), "prototype": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [i: bits32, u: bits32, n: undefined|null|bits32, s: string|bits32, o: undefined|bits32]

// CHECK:function params(i: int32, u: uint32, n: undefined|null|int32, s: string|uint32, o: undefined|uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS3.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %6 = NumberToBitsInst (:bits32) %5: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: bits32, [%VS3.u]: bits32
// CHECK-NEXT:  %8 = LoadParamInst (:undefined|null|int32) %n: undefined|null|int32
// CHECK-NEXT:  %9 = NumberToBitsInst (:undefined|null|bits32) %8: undefined|null|int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: undefined|null|bits32, [%VS3.n]: undefined|null|bits32
// CHECK-NEXT:  %11 = LoadParamInst (:string|uint32) %s: string|uint32
// CHECK-NEXT:  %12 = NumberToBitsInst (:string|bits32) %11: string|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: string|bits32, [%VS3.s]: string|bits32
// CHECK-NEXT:  %14 = LoadParamInst (:undefined|uint32) %o: undefined|uint32
// CHECK-NEXT:  %15 = NumberToBitsInst (:undefined|bits32) %14: undefined|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: undefined|bits32, [%VS3.o]: undefined|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [i: bits32, n: undefined|null|bits32, j: bits32]

// CHECK:function defaults(i: undefined|int32, n: undefined|null|uint32, j: undefined|int32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS4.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS4.n]: undefined|null|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS4.j]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:undefined|int32) %i: undefined|int32
// CHECK-NEXT:  %6 = BinaryStrictlyNotEqualInst (:any) %5: undefined|int32, undefined: undefined
// CHECK-NEXT:       CondBranchInst %6: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %8 = UnionNarrowTrustedInst (:int32) %5: undefined|int32
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %11 = PhiInst (:int32) %8: int32, %BB1, -5: int32, %BB2
// CHECK-NEXT:  %12 = NumberToBitsInst (:bits32) %11: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS4.i]: bits32
// CHECK-NEXT:  %14 = LoadParamInst (:undefined|null|uint32) %n: undefined|null|uint32
// CHECK-NEXT:  %15 = BinaryStrictlyNotEqualInst (:any) %14: undefined|null|uint32, undefined: undefined
// CHECK-NEXT:        CondBranchInst %15: any, %BB4, %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %17 = UnionNarrowTrustedInst (:null|uint32) %14: undefined|null|uint32
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %20 = PhiInst (:null|uint32) %17: null|uint32, %BB4, 5: uint31, %BB5
// CHECK-NEXT:  %21 = NumberToBitsInst (:null|bits32) %20: null|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: null|bits32, [%VS4.n]: undefined|null|bits32
// CHECK-NEXT:  %23 = LoadParamInst (:undefined|int32) %j: undefined|int32
// CHECK-NEXT:  %24 = BinaryStrictlyNotEqualInst (:any) %23: undefined|int32, undefined: undefined
// CHECK-NEXT:        CondBranchInst %24: any, %BB7, %BB8
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  %26 = UnionNarrowTrustedInst (:int32) %23: undefined|int32
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  %28 = LoadFrameInst (:bits32) %1: environment, [%VS4.i]: bits32
// CHECK-NEXT:  %29 = SBitsToNumberInst (:int32) %28: bits32
// CHECK-NEXT:        BranchInst %BB9
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  %31 = PhiInst (:int32) %26: int32, %BB7, %29: int32, %BB8
// CHECK-NEXT:  %32 = NumberToBitsInst (:bits32) %31: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %32: bits32, [%VS4.j]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [a: bits32, b: undefined|null|bits32, x: bits32, y: undefined|bits32]

// CHECK:function patterns(?anon_0_param: tuple(int32, undefined|null|uint32), ?anon_1_param: exactObject(x: uint32, y: undefined|int32)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS5.a]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS5.b]: undefined|null|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS5.x]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS5.y]: undefined|bits32
// CHECK-NEXT:  %6 = LoadParamInst (:tuple(int32, undefined|null|uint32)) %?anon_0_param: tuple(int32, undefined|null|uint32)
// CHECK-NEXT:  %7 = PrLoadInst (:int32) %6: tuple(int32, undefined|null|uint32), 0: uint31, "0": string
// CHECK-NEXT:  %8 = NumberToBitsInst (:bits32) %7: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: bits32, [%VS5.a]: bits32
// CHECK-NEXT:  %10 = PrLoadInst (:undefined|null|uint32) %6: tuple(int32, undefined|null|uint32), 1: uint31, "1": string
// CHECK-NEXT:  %11 = NumberToBitsInst (:undefined|null|bits32) %10: undefined|null|uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: undefined|null|bits32, [%VS5.b]: undefined|null|bits32
// CHECK-NEXT:  %13 = LoadParamInst (:exactObject(x: uint32, y: undefined|int32)) %?anon_1_param: exactObject(x: uint32, y: undefined|int32)
// CHECK-NEXT:  %14 = PrLoadInst (:uint32) %13: exactObject(x: uint32, y: undefined|int32), 0: uint31, "x": string
// CHECK-NEXT:  %15 = NumberToBitsInst (:bits32) %14: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: bits32, [%VS5.x]: bits32
// CHECK-NEXT:  %17 = PrLoadInst (:undefined|int32) %13: exactObject(x: uint32, y: undefined|int32), 1: uint31, "y": string
// CHECK-NEXT:  %18 = BinaryStrictlyNotEqualInst (:any) %17: undefined|int32, undefined: undefined
// CHECK-NEXT:        CondBranchInst %18: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %20 = UnionNarrowTrustedInst (:int32) %17: undefined|int32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %23 = PhiInst (:int32) %20: int32, %BB1, 7: uint31, %BB2
// CHECK-NEXT:  %24 = NumberToBitsInst (:bits32) %23: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %24: bits32, [%VS5.y]: undefined|bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [i: bits32]

// CHECK:function result(i: int32): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS6.i]: bits32
// CHECK-NEXT:  %5 = LoadFrameInst (:bits32) %1: environment, [%VS6.i]: bits32
// CHECK-NEXT:  %6 = SBitsToNumberInst (:int32) %5: bits32
// CHECK-NEXT:       ReturnInst %6: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS7 []

// CHECK:function negativeZero(): undefined|null|uint32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:       ReturnInst 0: uint31
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [u: bits32, i: bits32, n: number]

// CHECK:function calls(u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: uint32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS8.u]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS8.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS8.n]: number
// CHECK-NEXT:  %7 = LoadFrameInst (:bits32) %1: environment, [%VS8.u]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: bits32, [%VS8.u]: bits32
// CHECK-NEXT:  %9 = LoadFrameInst (:function((int32) => int32)) %0: environment, [%VS2.result]: function((int32) => int32)
// CHECK-NEXT:  %10 = CallInst [njsf] (:int32) %9: function((int32) => int32), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: uint31
// CHECK-NEXT:  %11 = NumberToBitsInst (:bits32) %10: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: bits32, [%VS8.i]: bits32
// CHECK-NEXT:  %13 = LoadFrameInst (:function((int32) => int32)) %0: environment, [%VS2.result]: function((int32) => int32)
// CHECK-NEXT:  %14 = LoadFrameInst (:bits32) %1: environment, [%VS8.i]: bits32
// CHECK-NEXT:  %15 = SBitsToNumberInst (:int32) %14: bits32
// CHECK-NEXT:  %16 = CallInst [njsf] (:int32) %13: function((int32) => int32), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %15: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: int32, [%VS8.n]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS9 [i: bits32, n: undefined|null|bits32, s: string|bits32, o: bits32|exactObject(x: int32), z: bits32]

// CHECK:function unassigned(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS9: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS9.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS9.n]: undefined|null|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS9.s]: string|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS9.o]: bits32|exactObject(x: int32)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS9.z]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS9.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS9.n]: undefined|null|bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS9.s]: string|bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS9.o]: bits32|exactObject(x: int32)
// CHECK-NEXT:  %11 = LoadFrameInst (:bits32) %1: environment, [%VS9.i]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: bits32, [%VS9.z]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS10 [i: bits32, n: number, a: any, o: exactObject(i: int32, n: number), j: bits32]

// CHECK:function stores(i: int32, n: number, a: any, o: exactObject(i: int32, n: number)): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS10: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS10.i]: bits32
// CHECK-NEXT:  %5 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %5: number, [%VS10.n]: number
// CHECK-NEXT:  %7 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: any, [%VS10.a]: any
// CHECK-NEXT:  %9 = LoadParamInst (:exactObject(i: int32, n: number)) %o: exactObject(i: int32, n: number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: exactObject(i: int32, n: number), [%VS10.o]: exactObject(i: int32, n: number)
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS10.j]: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:bits32) %1: environment, [%VS10.i]: bits32
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: int32, [%VS10.n]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: bits32, [%VS10.j]: bits32
// CHECK-NEXT:  %16 = LoadFrameInst (:exactObject(i: int32, n: number)) %1: environment, [%VS10.o]: exactObject(i: int32, n: number)
// CHECK-NEXT:  %17 = LoadFrameInst (:exactObject(i: int32, n: number)) %1: environment, [%VS10.o]: exactObject(i: int32, n: number)
// CHECK-NEXT:  %18 = LoadFrameInst (:bits32) %1: environment, [%VS10.i]: bits32
// CHECK-NEXT:  %19 = SBitsToNumberInst (:int32) %18: bits32
// CHECK-NEXT:        PrStoreInst %19: int32, %17: exactObject(i: int32, n: number), 1: uint31, "n": string, true: boolean
// CHECK-NEXT:        StoreFrameInst %1: environment, %18: bits32, [%VS10.j]: bits32
// CHECK-NEXT:  %22 = SBitsToNumberInst (:int32) %18: bits32
// CHECK-NEXT:        PrStoreInst %22: int32, %16: exactObject(i: int32, n: number), 0: uint31, "i": string, true: boolean
// CHECK-NEXT:  %24 = LoadFrameInst (:exactObject(i: int32, n: number)) %1: environment, [%VS10.o]: exactObject(i: int32, n: number)
// CHECK-NEXT:  %25 = PrLoadInst (:int32) %24: exactObject(i: int32, n: number), 0: uint31, "i": string
// CHECK-NEXT:  %26 = NumberToBitsInst (:bits32) %25: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: bits32, [%VS10.j]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: int32, [%VS10.a]: any
// CHECK-NEXT:        StoreFrameInst %1: environment, 5: bits32, [%VS10.j]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, 5: uint31, [%VS10.n]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: bits32, [%VS10.j]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS11 [?anon_0_this: any, ?anon_1_new.target: undefined|object, n: bits32, i: bits32]

// CHECK:scope %VS12 [i: bits32]

// CHECK:function loop(n: int32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS11: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: any, [%VS11.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS11.?anon_1_new.target]: undefined|object
// CHECK-NEXT:  %6 = LoadParamInst (:int32) %n: int32
// CHECK-NEXT:  %7 = NumberToBitsInst (:bits32) %6: int32
// CHECK-NEXT:       StoreFrameInst %2: environment, %7: bits32, [%VS11.n]: bits32
// CHECK-NEXT:       StoreFrameInst %2: environment, 0: bits32, [%VS11.i]: bits32
// CHECK-NEXT:        StoreFrameInst %2: environment, 0: bits32, [%VS11.i]: bits32
// CHECK-NEXT:  %11 = LoadFrameInst (:bits32) %2: environment, [%VS11.n]: bits32
// CHECK-NEXT:  %12 = BNeqInst (:boolean) %11: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %12: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %14 = CreateScopeInst (:environment) %VS12: any, %2: environment
// CHECK-NEXT:        StoreFrameInst %14: environment, 0: bits32, [%VS12.i]: bits32
// CHECK-NEXT:  %16 = LoadFrameInst (:bits32) %2: environment, [%VS11.i]: bits32
// CHECK-NEXT:        StoreFrameInst %14: environment, %16: bits32, [%VS12.i]: bits32
// CHECK-NEXT:  %18 = CreateFunctionInst (:function(() => int32)) %14: environment, %VS12: any, %" 2#"(): functionCode(() => int32)
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %21 = LoadFrameInst (:bits32) %2: environment, [%VS11.n]: bits32
// CHECK-NEXT:  %22 = BNeqInst (:boolean) %21: bits32, 0: bits32
// CHECK-NEXT:        CondBranchInst %22: boolean, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %14: environment, [%VS12.i]: bits32
// CHECK-NEXT:        StoreFrameInst %2: environment, %24: bits32, [%VS11.i]: bits32
// CHECK-NEXT:        StoreFrameInst %2: environment, 0: bits32, [%VS11.n]: bits32
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:function_end

// CHECK:scope %VS13 [i: bits32, u: bits32, i#1: bits32, u#1: undefined|null|bits32]

// CHECK:function varOfParameter(i: undefined|int32, u: undefined|uint32): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS13: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS13.i]: bits32
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: bits32, [%VS13.u]: bits32
// CHECK-NEXT:  %4 = LoadParamInst (:undefined|int32) %i: undefined|int32
// CHECK-NEXT:  %5 = BinaryStrictlyNotEqualInst (:any) %4: undefined|int32, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %7 = UnionNarrowTrustedInst (:int32) %4: undefined|int32
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %10 = PhiInst (:int32) %7: int32, %BB1, 5: uint31, %BB2
// CHECK-NEXT:  %11 = NumberToBitsInst (:bits32) %10: int32
// CHECK-NEXT:        StoreFrameInst %1: environment, %11: bits32, [%VS13.i]: bits32
// CHECK-NEXT:  %13 = LoadParamInst (:undefined|uint32) %u: undefined|uint32
// CHECK-NEXT:  %14 = BinaryStrictlyNotEqualInst (:any) %13: undefined|uint32, undefined: undefined
// CHECK-NEXT:        CondBranchInst %14: any, %BB4, %BB5
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %16 = UnionNarrowTrustedInst (:uint32) %13: undefined|uint32
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        BranchInst %BB6
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  %19 = PhiInst (:uint32) %16: uint32, %BB4, 6: uint31, %BB5
// CHECK-NEXT:  %20 = NumberToBitsInst (:bits32) %19: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %20: bits32, [%VS13.u]: bits32
// CHECK-NEXT:  %22 = LoadFrameInst (:bits32) %1: environment, [%VS13.i]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: bits32, [%VS13.i#1]: bits32
// CHECK-NEXT:  %24 = LoadFrameInst (:bits32) %1: environment, [%VS13.u]: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %24: bits32, [%VS13.u#1]: undefined|null|bits32
// CHECK-NEXT:  %26 = LoadFrameInst (:bits32) %1: environment, [%VS13.i#1]: bits32
// CHECK-NEXT:  %27 = SBitsToNumberInst (:int32) %26: bits32
// CHECK-NEXT:        ReturnInst %27: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS14 [a: any, c: number, i: bits32, u: bits32]

// CHECK:function numbers(a: any, c: number, i: int32, u: uint32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS14: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %a: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS14.a]: any
// CHECK-NEXT:  %4 = LoadParamInst (:number) %c: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: number, [%VS14.c]: number
// CHECK-NEXT:  %6 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %7 = NumberToBitsInst (:bits32) %6: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: bits32, [%VS14.i]: bits32
// CHECK-NEXT:  %9 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %10 = NumberToBitsInst (:bits32) %9: uint32
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: bits32, [%VS14.u]: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:bits32) %1: environment, [%VS14.i]: bits32
// CHECK-NEXT:  %13 = SBitsToNumberInst (:int32) %12: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: int32, [%VS14.a]: any
// CHECK-NEXT:  %15 = LoadFrameInst (:bits32) %1: environment, [%VS14.u]: bits32
// CHECK-NEXT:  %16 = UBitsToNumberInst (:uint32) %15: bits32
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: uint32, [%VS14.c]: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function generator(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS2: any, %"generator 1#"(): functionCode((uint32) => any)
// CHECK-NEXT:       ReturnInst %2: object
// CHECK-NEXT:function_end

// CHECK:scope %VS15 []

// CHECK:arrow get(): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS15: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:bits32) %0: environment, [%VS2.captured]: bits32
// CHECK-NEXT:  %3 = SBitsToNumberInst (:int32) %2: bits32
// CHECK-NEXT:       ReturnInst %3: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS16 [n: number]

// CHECK:arrow set(n: number): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS16: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %n: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS16.n]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS16.n]: number
// CHECK-NEXT:  %5 = NumberToBitsInst (:bits32) %4: number
// CHECK-NEXT:  %6 = SBitsToNumberInst (:int32) %5: bits32
// CHECK-NEXT:  %7 = FNotEqualInst (:boolean) %6: int32, %4: number
// CHECK-NEXT:       CondBranchInst %7: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       ThrowTypeErrorInst "Checked cast failed": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        StoreFrameInst %0: environment, %5: bits32, [%VS2.captured]: bits32
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS17 [i: bits32]

// CHECK:arrow update(i: int32): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS17: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS17.i]: bits32
// CHECK-NEXT:  %5 = LoadFrameInst (:bits32) %1: environment, [%VS17.i]: bits32
// CHECK-NEXT:       StoreFrameInst %0: environment, %5: bits32, [%VS2.captured]: bits32
// CHECK-NEXT:  %7 = SBitsToNumberInst (:int32) %5: bits32
// CHECK-NEXT:       ReturnInst %7: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS18 [i: bits32]

// CHECK:function "set 1#"(i: int32): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS18: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %3 = NumberToBitsInst (:bits32) %2: int32
// CHECK-NEXT:       StoreFrameInst %1: environment, %3: bits32, [%VS18.i]: bits32
// CHECK-NEXT:  %5 = LoadFrameInst (:uninit|classConstructor(C)) %0: environment, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %6 = ThrowIfInst (:classConstructor(C)) %5: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:       StoreFrameInst %0: environment, 7: bits32, [%VS2.n]: undefined|null|bits32
// CHECK-NEXT:  %8 = LoadFrameInst (:uninit|classConstructor(C)) %0: environment, [%VS2.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %9 = ThrowIfInst (:classConstructor(C)) %8: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %10 = LoadFrameInst (:bits32) %1: environment, [%VS18.i]: bits32
// CHECK-NEXT:        StoreFrameInst %0: environment, %10: bits32, [%VS2.i]: bits32
// CHECK-NEXT:  %12 = SBitsToNumberInst (:int32) %10: bits32
// CHECK-NEXT:        ReturnInst %12: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS19 []

// CHECK:function C(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS19: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS20 []

// CHECK:function <static_elements_initializer:C>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS20: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %0: environment, 3: bits32, [%VS2.i]: bits32
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS21 []

// CHECK:function "get 1#"(): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS21: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:bits32) %0: environment, [%VS2.i]: bits32
// CHECK-NEXT:  %3 = SBitsToNumberInst (:int32) %2: bits32
// CHECK-NEXT:       ReturnInst %3: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS22 []

// CHECK:function D(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS22: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS23 []

// CHECK:function <instance_members_initializer:F>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(F)) %<this>: classInstance(F)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS23: any, %1: environment
// CHECK-NEXT:       PrStoreInst 0: uint31, %0: classInstance(F), 0: uint31, "i": string, true: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS24 [i: bits32]

// CHECK:base constructor F(i: int32): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(F)) %<this>: classInstance(F)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS24: any, %1: environment
// CHECK-NEXT:  %3 = LoadParamInst (:int32) %i: int32
// CHECK-NEXT:  %4 = NumberToBitsInst (:bits32) %3: int32
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: bits32, [%VS24.i]: bits32
// CHECK-NEXT:  %6 = LoadFrameInst (:object) %1: environment, [%VS2.<fieldInitFuncVar:F>]: object
// CHECK-NEXT:  %7 = CallInst (:undefined) %6: object, %<instance_members_initializer:F>(): functionCode((this: classInstance(F)) => undefined), true: boolean, empty: any, undefined: undefined, %0: classInstance(F)
// CHECK-NEXT:  %8 = LoadFrameInst (:bits32) %2: environment, [%VS24.i]: bits32
// CHECK-NEXT:  %9 = SBitsToNumberInst (:int32) %8: bits32
// CHECK-NEXT:        PrStoreInst %9: int32, %0: classInstance(F), 0: uint31, "i": string, true: boolean
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS25 []

// CHECK:arrow " 2#"(): int32 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS12: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS25: any, %0: environment
// CHECK-NEXT:  %2 = LoadFrameInst (:bits32) %0: environment, [%VS12.i]: bits32
// CHECK-NEXT:  %3 = SBitsToNumberInst (:int32) %2: bits32
// CHECK-NEXT:       ReturnInst %3: int32
// CHECK-NEXT:function_end

// CHECK:scope %VS26 [u: bits32, v: bits32]

// CHECK:generator inner "generator 1#"(u: uint32): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS26: any, %4: environment
// CHECK-NEXT:  %6 = LoadParamInst (:uint32) %u: uint32
// CHECK-NEXT:  %7 = NumberToBitsInst (:bits32) %6: uint32
// CHECK-NEXT:       StoreFrameInst %5: environment, %7: bits32, [%VS26.u]: bits32
// CHECK-NEXT:       StoreFrameInst %5: environment, 0: bits32, [%VS26.v]: bits32
// CHECK-NEXT:  %10 = LoadFrameInst (:bits32) %5: environment, [%VS26.u]: bits32
// CHECK-NEXT:        StoreFrameInst %5: environment, %10: bits32, [%VS26.v]: bits32
// CHECK-NEXT:  %12 = LoadFrameInst (:bits32) %5: environment, [%VS26.v]: bits32
// CHECK-NEXT:  %13 = UBitsToNumberInst (:uint32) %12: bits32
// CHECK-NEXT:  %14 = AllocStackInst (:boolean) $?anon_1_isReturn: any
// CHECK-NEXT:        SaveAndYieldInst %13: uint32, false: boolean, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        ReturnInst %1: any
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %17 = ResumeGeneratorInst (:any) %14: boolean
// CHECK-NEXT:  %18 = LoadStackInst (:boolean) %14: boolean
// CHECK-NEXT:        CondBranchInst %18: boolean, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %20 = LoadFrameInst (:bits32) %5: environment, [%VS26.v]: bits32
// CHECK-NEXT:  %21 = UBitsToNumberInst (:uint32) %20: bits32
// CHECK-NEXT:        ReturnInst %21: uint32
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ReturnInst %17: any
// CHECK-NEXT:function_end
