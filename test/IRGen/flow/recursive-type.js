/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xdump-functions=json,numStr,fself,gnull,firstFA,bself,firstA,firstK -typed -dump-ir -O0 %s | %FileCheckOrRegen --match-full-lines %s

// Recursive types whose cycle runs through an array or a function type.
// Lowering them must terminate, and so must dumping them: a cycle prints as a
// back-reference `^N` to the N-th enclosing array or function type.

(function () {

// Cycle through an array: number|string|array(<the same union>).
type Json = number | string | Json[];
function json(j: Json): Json {
  return j;
}

// A non-recursive array of a union prints the union's arms.
function numStr(xs: (number | string)[]): (number | string)[] {
  return xs;
}

// Cycle through a function's return type, with and without a union.
type F = (x: number) => F;
function fself(x: number): F {
  return fself;
}
type G = (x: number) => G | null;
function gnull(x: number): G | null {
  return x > 0 ? gnull : null;
}

// Cycle through a function's parameter and an array.
type FA = (x: FA[]) => number;
function firstFA(xs: FA[]): FA {
  return xs[0];
}

// Mutual recursion between an array alias and a function alias.
type A = B[];
type B = (a: A) => B;
function bself(a: A): B {
  return bself;
}
function firstA(a: A): B {
  return a[0];
}

// A class whose field is an array of functions returning the class.
class K {
  fs: (() => K)[];
  constructor() {
    this.fs = [];
  }
}
function firstK(k: K): () => K {
  return k.fs[0];
}

})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [json: function((#1=(string|number|array(string|number|^1))) => #1), numStr: function((#1=array(string|number)) => #1), fself: function((number) => ^1), gnull: function((number) => null|^1), firstFA: function((array(#1=function((^2) => number))) => #1), bself: function((array(^2)) => ^1), firstA: function((array(^2)) => ^1), K: uninit|classConstructor(K), firstK: function((classInstance(K)) => function(() => classInstance(K))), ?K.prototype: classInstance()]

// CHECK:scope %VS1 [j: string|number|array(string|number|^1)]

// CHECK:function json(j: string|number|array(string|number|^1)): string|number|array(string|number|^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:string|number|array(string|number|^1)) %j: string|number|array(string|number|^1)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: string|number|array(string|number|^1), [%VS1.j]: string|number|array(string|number|^1)
// CHECK-NEXT:  %4 = LoadFrameInst (:string|number|array(string|number|^1)) %1: environment, [%VS1.j]: string|number|array(string|number|^1)
// CHECK-NEXT:       ReturnInst %4: string|number|array(string|number|^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [xs: array(string|number)]

// CHECK:function numStr(xs: array(string|number)): array(string|number) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(string|number)) %xs: array(string|number)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(string|number), [%VS2.xs]: array(string|number)
// CHECK-NEXT:  %4 = LoadFrameInst (:array(string|number)) %1: environment, [%VS2.xs]: array(string|number)
// CHECK-NEXT:       ReturnInst %4: array(string|number)
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [x: number]

// CHECK:function fself(x: number): function((number) => ^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS3.x]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:function((number) => ^1)) %0: environment, [%VS0.fself]: function((number) => ^1)
// CHECK-NEXT:       ReturnInst %4: function((number) => ^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [x: number]

// CHECK:function gnull(x: number): null|function((number) => null|^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS4.x]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS4.x]: number
// CHECK-NEXT:  %5 = BinaryGreaterThanInst (:boolean) %4: number, 0: uint31
// CHECK-NEXT:       CondBranchInst %5: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %8 = LoadFrameInst (:function((number) => null|^1)) %0: environment, [%VS0.gnull]: function((number) => null|^1)
// CHECK-NEXT:       BranchInst %BB3
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %10 = PhiInst (:null|function((number) => null|^1)) %8: function((number) => null|^1), %BB2, null: null, %BB1
// CHECK-NEXT:        ReturnInst %10: null|function((number) => null|^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [xs: array(function((^2) => number))]

// CHECK:function firstFA(xs: array(function((^2) => number))): function((array(^2)) => number) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(function((^2) => number))) %xs: array(function((^2) => number))
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(function((^2) => number)), [%VS5.xs]: array(function((^2) => number))
// CHECK-NEXT:  %4 = LoadFrameInst (:array(function((^2) => number))) %1: environment, [%VS5.xs]: array(function((^2) => number))
// CHECK-NEXT:  %5 = FastArrayLoadInst (:function((array(^2)) => number)) %4: array(function((^2) => number)), 0: uint31
// CHECK-NEXT:       ReturnInst %5: function((array(^2)) => number)
// CHECK-NEXT:function_end

// CHECK:scope %VS6 [a: array(function((^2) => ^1))]

// CHECK:function bself(a: array(function((^2) => ^1))): function((array(^2)) => ^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS6: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(function((^2) => ^1))) %a: array(function((^2) => ^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(function((^2) => ^1)), [%VS6.a]: array(function((^2) => ^1))
// CHECK-NEXT:  %4 = LoadFrameInst (:function((array(^2)) => ^1)) %0: environment, [%VS0.bself]: function((array(^2)) => ^1)
// CHECK-NEXT:       ReturnInst %4: function((array(^2)) => ^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [a: array(function((^2) => ^1))]

// CHECK:function firstA(a: array(function((^2) => ^1))): function((array(^2)) => ^1) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:array(function((^2) => ^1))) %a: array(function((^2) => ^1))
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: array(function((^2) => ^1)), [%VS7.a]: array(function((^2) => ^1))
// CHECK-NEXT:  %4 = LoadFrameInst (:array(function((^2) => ^1))) %1: environment, [%VS7.a]: array(function((^2) => ^1))
// CHECK-NEXT:  %5 = FastArrayLoadInst (:function((array(^2)) => ^1)) %4: array(function((^2) => ^1)), 0: uint31
// CHECK-NEXT:       ReturnInst %5: function((array(^2)) => ^1)
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [k: classInstance(K)]

// CHECK:function firstK(k: classInstance(K)): function(() => classInstance(K)) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:classInstance(K)) %k: classInstance(K)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: classInstance(K), [%VS8.k]: classInstance(K)
// CHECK-NEXT:  %4 = LoadFrameInst (:classInstance(K)) %1: environment, [%VS8.k]: classInstance(K)
// CHECK-NEXT:  %5 = PrLoadInst (:uninit|array(function(() => classInstance(K)))) %4: classInstance(K), 0: uint31, "fs": string
// CHECK-NEXT:  %6 = ThrowIfInst (:array(function(() => classInstance(K)))) %5: uninit|array(function(() => classInstance(K))), type(uninit)
// CHECK-NEXT:  %7 = FastArrayLoadInst (:function(() => classInstance(K))) %6: array(function(() => classInstance(K))), 0: uint31
// CHECK-NEXT:       ReturnInst %7: function(() => classInstance(K))
// CHECK-NEXT:function_end
