/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -O0 -Xdump-functions=main,B,"<instance_members_initializer:B>","<static_elements_initializer:B>" -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// The implicit constructor takes the parameters of the nearest explicit
// ancestor constructor, with its class instance as 'this'. The instance
// initializer's 'this' is the class instance, and the static initializer's
// is the class constructor closure it is called with.

'use strict';

function main(): void {
  class A {
    constructor(x: number, y?: string, ...r: number[]) {}
  }
  class B extends A {
    f: number = 1;
    static s: number = 2;
    static g: () => mixed = (): mixed => this;
  }
  B.g();
  new B(1);
}
main();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [exports: any, main: function(() => undefined)]

// CHECK:scope %VS1 [A: uninit|classConstructor(A), B: uninit|classConstructor(B), s: number, g: uninit|function(() => any), ?A.prototype: classInstance(), <fieldInitFuncVar:B>: object, ?B.prototype: classInstance()]

// CHECK:function main(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.B]: uninit|classConstructor(B)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.s]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.g]: uninit|function(() => any)
// CHECK-NEXT:  %6 = CreateFunctionInst (:classConstructor(A)) %1: environment, %VS1: any, %A(): functionCode((this: classInstance(A), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: classConstructor(A), [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %8 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %9 = UnionNarrowTrustedInst (:classInstance()) %8: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: classInstance(), [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %9: classInstance(), %6: classConstructor(A), "prototype": string
// CHECK-NEXT:  %12 = LoadFrameInst (:uninit|classConstructor(A)) %1: environment, [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %13 = ThrowIfInst (:classConstructor(A)) %12: uninit|classConstructor(A), type(uninit)
// CHECK-NEXT:  %14 = CreateFunctionInst (:function((this: classInstance(B)) => undefined)) %1: environment, %VS1: any, %<instance_members_initializer:B>(): functionCode((this: classInstance(B)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: function((this: classInstance(B)) => undefined), [%VS1.<fieldInitFuncVar:B>]: object
// CHECK-NEXT:  %16 = CreateFunctionInst (:classConstructor(B)) %1: environment, %VS1: any, %B(): functionCode((this: classInstance(B), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: classConstructor(B), [%VS1.B]: uninit|classConstructor(B)
// CHECK-NEXT:  %18 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:  %19 = UnionNarrowTrustedInst (:object) %18: classInstance()
// CHECK-NEXT:  %20 = AllocTypedNonEnumObjectInst (:object) %19: object
// CHECK-NEXT:  %21 = UnionNarrowTrustedInst (:classInstance()) %20: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: classInstance(), [%VS1.?B.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %21: classInstance(), %16: classConstructor(B), "prototype": string
// CHECK-NEXT:  %24 = CreateFunctionInst (:function((this: classConstructor(B)) => undefined)) %1: environment, %VS1: any, %<static_elements_initializer:B>(): functionCode((this: classConstructor(B)) => undefined)
// CHECK-NEXT:  %25 = CallInst (:undefined) %24: function((this: classConstructor(B)) => undefined), %<static_elements_initializer:B>(): functionCode((this: classConstructor(B)) => undefined), true: boolean, %1: environment, undefined: undefined, %16: classConstructor(B)
// CHECK-NEXT:  %26 = LoadFrameInst (:uninit|classConstructor(B)) %1: environment, [%VS1.B]: uninit|classConstructor(B)
// CHECK-NEXT:  %27 = ThrowIfInst (:classConstructor(B)) %26: uninit|classConstructor(B), type(uninit)
// CHECK-NEXT:  %28 = LoadFrameInst (:uninit|function(() => any)) %1: environment, [%VS1.g]: uninit|function(() => any)
// CHECK-NEXT:  %29 = ThrowIfInst (:function(() => any)) %28: uninit|function(() => any), type(uninit)
// CHECK-NEXT:  %30 = CallInst [njsf] (:any) %29: function(() => any), empty: any, false: boolean, empty: any, undefined: undefined, %27: classConstructor(B)
// CHECK-NEXT:  %31 = LoadFrameInst (:uninit|classConstructor(B)) %1: environment, [%VS1.B]: uninit|classConstructor(B)
// CHECK-NEXT:  %32 = ThrowIfInst (:classConstructor(B)) %31: uninit|classConstructor(B), type(uninit)
// CHECK-NEXT:  %33 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?B.prototype]: classInstance()
// CHECK-NEXT:  %34 = AllocTypedObjectInst (:object) %33: classInstance(), "f": string, 0: uint31
// CHECK-NEXT:  %35 = UnionNarrowTrustedInst (:classInstance(B)) %34: object
// CHECK-NEXT:  %36 = CallInst (:any) %32: classConstructor(B), %B(): functionCode((this: classInstance(B), number, string=, ...array(number)) => undefined), true: boolean, empty: any, %32: classConstructor(B), %35: classInstance(B), 1: uint31
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function <instance_members_initializer:B>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(B)) %<this>: classInstance(B)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS2: any, %1: environment
// CHECK-NEXT:       PrStoreInst 1: uint31, %0: classInstance(B), 0: uint31, "f": string, true: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 []

// CHECK:derived constructor B(x: number, y: undefined|string): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(B)) %<this>: classInstance(B)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS3: any, %1: environment
// CHECK-NEXT:  %3 = LoadParamInst (:number) %x: number
// CHECK-NEXT:  %4 = LoadParamInst (:undefined|string) %y: undefined|string
// CHECK-NEXT:  %5 = LoadFrameInst (:uninit|classConstructor(A)) %1: environment, [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %6 = ThrowIfInst (:classConstructor(A)) %5: uninit|classConstructor(A), type(uninit)
// CHECK-NEXT:  %7 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %8 = CallBuiltinInst (:any) [HermesBuiltin.copyRestArgs]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: uint31
// CHECK-NEXT:  %9 = CallBuiltinInst (:any) [HermesBuiltin.applyWithNewTarget]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: classConstructor(A), %8: any, %0: classInstance(B), %7: object
// CHECK-NEXT:  %10 = LoadFrameInst (:object) %1: environment, [%VS1.<fieldInitFuncVar:B>]: object
// CHECK-NEXT:  %11 = CallInst (:undefined) %10: object, %<instance_members_initializer:B>(): functionCode((this: classInstance(B)) => undefined), true: boolean, empty: any, undefined: undefined, %0: classInstance(B)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [?anon_0_this: any, ?anon_1_new.target: undefined|object]

// CHECK:function <static_elements_initializer:B>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classConstructor(B)) %<this>: classConstructor(B)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS4: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: classConstructor(B), [%VS4.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS4.?anon_1_new.target]: undefined|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 2: uint31, [%VS1.s]: number
// CHECK-NEXT:  %7 = CreateFunctionInst (:function(() => any)) %2: environment, %VS4: any, %" 2#"(): functionCode(() => any)
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: function(() => any), [%VS1.g]: uninit|function(() => any)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
