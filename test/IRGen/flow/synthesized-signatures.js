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

// CHECK:scope %VS0 [exports: any, main: any]

// CHECK:scope %VS1 [A: any, B: any, s: number, g: empty|function(() => any), ?A.prototype: classInstance(), <fieldInitFuncVar:B>: object, ?B.prototype: classInstance()]

// CHECK:function main(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS1.A]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, undefined: undefined, [%VS1.B]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: number, [%VS1.s]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, empty: empty, [%VS1.g]: empty|function(() => any)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((this: classInstance(A), number, string=, ...array(number)) => undefined)) %1: environment, %VS1: any, %A(): functionCode((this: classInstance(A), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((this: classInstance(A), number, string=, ...array(number)) => undefined), [%VS1.A]: any
// CHECK-NEXT:  %8 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %9 = UnionNarrowTrustedInst (:classInstance()) %8: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %9: classInstance(), [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %9: classInstance(), %6: function((this: classInstance(A), number, string=, ...array(number)) => undefined), "prototype": string
// CHECK-NEXT:  %12 = LoadFrameInst (:any) %1: environment, [%VS1.A]: any
// CHECK-NEXT:  %13 = CheckedTypeCastInst (:function((this: classInstance(A), number, string=, ...array(number)) => undefined)) %12: any, type(function((this: classInstance(A), number, string=, ...array(number)) => undefined))
// CHECK-NEXT:  %14 = CreateFunctionInst (:function((this: classInstance(B)) => undefined)) %1: environment, %VS1: any, %<instance_members_initializer:B>(): functionCode((this: classInstance(B)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %14: function((this: classInstance(B)) => undefined), [%VS1.<fieldInitFuncVar:B>]: object
// CHECK-NEXT:  %16 = CreateFunctionInst (:function((this: classInstance(B), number, string=, ...array(number)) => undefined)) %1: environment, %VS1: any, %B(): functionCode((this: classInstance(B), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: function((this: classInstance(B), number, string=, ...array(number)) => undefined), [%VS1.B]: any
// CHECK-NEXT:  %18 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:  %19 = UnionNarrowTrustedInst (:object) %18: classInstance()
// CHECK-NEXT:  %20 = AllocTypedNonEnumObjectInst (:object) %19: object
// CHECK-NEXT:  %21 = UnionNarrowTrustedInst (:classInstance()) %20: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %21: classInstance(), [%VS1.?B.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %21: classInstance(), %16: function((this: classInstance(B), number, string=, ...array(number)) => undefined), "prototype": string
// CHECK-NEXT:  %24 = CreateFunctionInst (:function((this: function((this: classInstance(B), number, string=, ...array(number)) => undefined)) => undefined)) %1: environment, %VS1: any, %<static_elements_initializer:B>(): functionCode((this: function((this: classInstance(B), number, string=, ...array(number)) => undefined)) => undefined)
// CHECK-NEXT:  %25 = CallInst (:undefined) %24: function((this: function((this: classInstance(B), number, string=, ...array(number)) => undefined)) => undefined), %<static_elements_initializer:B>(): functionCode((this: function((this: classInstance(B), number, string=, ...array(number)) => undefined)) => undefined), true: boolean, %1: environment, undefined: undefined, %16: function((this: classInstance(B), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:  %26 = LoadFrameInst (:any) %1: environment, [%VS1.B]: any
// CHECK-NEXT:  %27 = CheckedTypeCastInst (:object) %26: any, type(object)
// CHECK-NEXT:  %28 = LoadFrameInst (:empty|function(() => any)) %1: environment, [%VS1.g]: empty|function(() => any)
// CHECK-NEXT:  %29 = ThrowIfInst (:function(() => any)) %28: empty|function(() => any), type(empty)
// CHECK-NEXT:  %30 = CallInst [njsf] (:any) %29: function(() => any), empty: any, false: boolean, empty: any, undefined: undefined, %27: object
// CHECK-NEXT:  %31 = LoadFrameInst (:any) %1: environment, [%VS1.B]: any
// CHECK-NEXT:  %32 = CheckedTypeCastInst (:object) %31: any, type(object)
// CHECK-NEXT:  %33 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?B.prototype]: classInstance()
// CHECK-NEXT:  %34 = AllocTypedObjectInst (:object) %33: classInstance(), "f": string, 0: number
// CHECK-NEXT:  %35 = UnionNarrowTrustedInst (:classInstance(B)) %34: object
// CHECK-NEXT:  %36 = CallInst (:any) %32: object, %B(): functionCode((this: classInstance(B), number, string=, ...array(number)) => undefined), true: boolean, empty: any, %32: object, %35: classInstance(B), 1: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function <instance_members_initializer:B>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(B)) %<this>: classInstance(B)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS2: any, %1: environment
// CHECK-NEXT:       PrStoreInst 1: number, %0: classInstance(B), 0: number, "f": string, true: boolean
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
// CHECK-NEXT:  %5 = LoadFrameInst (:any) %1: environment, [%VS1.A]: any
// CHECK-NEXT:  %6 = CheckedTypeCastInst (:function((this: classInstance(A), number, string=, ...array(number)) => undefined)) %5: any, type(function((this: classInstance(A), number, string=, ...array(number)) => undefined))
// CHECK-NEXT:  %7 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %8 = CallBuiltinInst (:any) [HermesBuiltin.copyRestArgs]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: number
// CHECK-NEXT:  %9 = CallBuiltinInst (:any) [HermesBuiltin.applyWithNewTarget]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: function((this: classInstance(A), number, string=, ...array(number)) => undefined), %8: any, %0: classInstance(B), %7: object
// CHECK-NEXT:  %10 = LoadFrameInst (:object) %1: environment, [%VS1.<fieldInitFuncVar:B>]: object
// CHECK-NEXT:  %11 = CallInst (:undefined) %10: object, %<instance_members_initializer:B>(): functionCode((this: classInstance(B)) => undefined), true: boolean, empty: any, undefined: undefined, %0: classInstance(B)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [?anon_0_this: any, ?anon_1_new.target: undefined|object]

// CHECK:function <static_elements_initializer:B>(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:function((this: classInstance(B), number, string=, ...array(number)) => undefined)) %<this>: function((this: classInstance(B), number, string=, ...array(number)) => undefined)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS4: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: function((this: classInstance(B), number, string=, ...array(number)) => undefined), [%VS4.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS4.?anon_1_new.target]: undefined|object
// CHECK-NEXT:       StoreFrameInst %1: environment, 2: number, [%VS1.s]: number
// CHECK-NEXT:  %7 = CreateFunctionInst (:function(() => any)) %2: environment, %VS4: any, %" 2#"(): functionCode(() => any)
// CHECK-NEXT:       StoreFrameInst %1: environment, %7: function(() => any), [%VS1.g]: empty|function(() => any)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
