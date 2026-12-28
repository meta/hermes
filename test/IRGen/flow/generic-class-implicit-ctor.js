/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -O0 -typed -dump-ir -Xno-dump-functions=global %s | %FileCheckOrRegen %s --match-full-lines

class A<T> {
  foo(): void {
    print('foo');
  }
}

var a: A<number> = new A<number>();
a.foo();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:scope %VS1 [exports: any, a: uninit|classInstance(A), A: uninit|classConstructor(A), ?A.prototype: classInstance()]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.a]: uninit|classInstance(A)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %6 = CreateFunctionInst (:classConstructor(A)) %1: environment, %VS1: any, %A(): functionCode((this: classInstance(A)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: classConstructor(A), [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((this: classInstance(A)) => undefined)) %1: environment, %VS1: any, %foo(): functionCode((this: classInstance(A)) => undefined)
// CHECK-NEXT:  %9 = AllocTypedNonEnumObjectInst (:object) null: null, "foo": string, %8: function((this: classInstance(A)) => undefined)
// CHECK-NEXT:  %10 = UnionNarrowTrustedInst (:classInstance()) %9: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: classInstance(), [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %10: classInstance(), %6: classConstructor(A), "prototype": string
// CHECK-NEXT:  %13 = LoadFrameInst (:uninit|classConstructor(A)) %1: environment, [%VS1.A]: uninit|classConstructor(A)
// CHECK-NEXT:  %14 = ThrowIfInst (:classConstructor(A)) %13: uninit|classConstructor(A), type(uninit)
// CHECK-NEXT:  %15 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?A.prototype]: classInstance()
// CHECK-NEXT:  %16 = AllocTypedObjectInst (:object) %15: classInstance()
// CHECK-NEXT:  %17 = UnionNarrowTrustedInst (:classInstance(A)) %16: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %17: classInstance(A), [%VS1.a]: uninit|classInstance(A)
// CHECK-NEXT:  %19 = LoadFrameInst (:uninit|classInstance(A)) %1: environment, [%VS1.a]: uninit|classInstance(A)
// CHECK-NEXT:  %20 = ThrowIfInst (:classInstance(A)) %19: uninit|classInstance(A), type(uninit)
// CHECK-NEXT:  %21 = TypedLoadParentInst (:object) %20: classInstance(A)
// CHECK-NEXT:  %22 = PrLoadInst (:function((this: classInstance(A)) => undefined)) %21: object, 0: uint31, "foo": string
// CHECK-NEXT:  %23 = CallInst [njsf] (:undefined) %22: function((this: classInstance(A)) => undefined), %foo(): functionCode((this: classInstance(A)) => undefined), true: boolean, empty: any, undefined: undefined, %20: classInstance(A)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function A(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 []

// CHECK:function foo(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "print": string
// CHECK-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, "foo": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
