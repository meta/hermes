/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -O0 -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

class Box {
  value: number;

  constructor() {
    this.value = 0;
  }

  @Hermes.final
  identity<T>(x: T): T {
    return x;
  }
}

let box: Box = new Box();

// Test explicit type arguments.
let a: number = box.identity<number>(42);
let b: string = box.identity<string>("hello");

// Test type inference.
let c: number = box.identity(42);
let d: string = box.identity("hello");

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

// CHECK:scope %VS1 [exports: any, Box: uninit|classConstructor(Box), identity: uninit|object, identity#1: uninit|object, box: uninit|classInstance(Box), a: number, b: string, c: number, d: string, ?Box.prototype: classInstance()]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.Box]: uninit|classConstructor(Box)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.identity]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.identity#1]: uninit|object
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:       StoreFrameInst %1: environment, 0: uint31, [%VS1.a]: number
// CHECK-NEXT:       StoreFrameInst %1: environment, "": string, [%VS1.b]: string
// CHECK-NEXT:        StoreFrameInst %1: environment, 0: uint31, [%VS1.c]: number
// CHECK-NEXT:        StoreFrameInst %1: environment, "": string, [%VS1.d]: string
// CHECK-NEXT:  %12 = CreateFunctionInst (:classConstructor(Box)) %1: environment, %VS1: any, %Box(): functionCode((this: classInstance(Box)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %12: classConstructor(Box), [%VS1.Box]: uninit|classConstructor(Box)
// CHECK-NEXT:  %14 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %15 = UnionNarrowTrustedInst (:classInstance()) %14: object
// CHECK-NEXT:  %16 = CreateFunctionInst (:function((this: classInstance(Box), number) => number)) %1: environment, %VS1: any, %identity(): functionCode((this: classInstance(Box), number) => number)
// CHECK-NEXT:        StoreFrameInst %1: environment, %16: function((this: classInstance(Box), number) => number), [%VS1.identity]: uninit|object
// CHECK-NEXT:  %18 = CreateFunctionInst (:function((this: classInstance(Box), string) => string)) %1: environment, %VS1: any, %"identity 1#"(): functionCode((this: classInstance(Box), string) => string)
// CHECK-NEXT:        StoreFrameInst %1: environment, %18: function((this: classInstance(Box), string) => string), [%VS1.identity#1]: uninit|object
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: classInstance(), [%VS1.?Box.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %15: classInstance(), %12: classConstructor(Box), "prototype": string
// CHECK-NEXT:  %22 = LoadFrameInst (:uninit|classConstructor(Box)) %1: environment, [%VS1.Box]: uninit|classConstructor(Box)
// CHECK-NEXT:  %23 = ThrowIfInst (:classConstructor(Box)) %22: uninit|classConstructor(Box), type(uninit)
// CHECK-NEXT:  %24 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?Box.prototype]: classInstance()
// CHECK-NEXT:  %25 = AllocTypedObjectInst (:object) %24: classInstance(), "value": string, 0: uint31
// CHECK-NEXT:  %26 = UnionNarrowTrustedInst (:classInstance(Box)) %25: object
// CHECK-NEXT:  %27 = CallInst (:any) %23: classConstructor(Box), %Box(): functionCode((this: classInstance(Box)) => undefined), true: boolean, empty: any, %23: classConstructor(Box), %26: classInstance(Box)
// CHECK-NEXT:        StoreFrameInst %1: environment, %26: classInstance(Box), [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:  %29 = LoadFrameInst (:uninit|classInstance(Box)) %1: environment, [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:  %30 = ThrowIfInst (:classInstance(Box)) %29: uninit|classInstance(Box), type(uninit)
// CHECK-NEXT:  %31 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.identity]: uninit|object
// CHECK-NEXT:  %32 = ThrowIfInst (:object) %31: uninit|object, type(uninit)
// CHECK-NEXT:  %33 = CallInst [njsf] (:number) %32: object, %identity(): functionCode((this: classInstance(Box), number) => number), true: boolean, empty: any, undefined: undefined, %30: classInstance(Box), 42: uint31
// CHECK-NEXT:        StoreFrameInst %1: environment, %33: number, [%VS1.a]: number
// CHECK-NEXT:  %35 = LoadFrameInst (:uninit|classInstance(Box)) %1: environment, [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:  %36 = ThrowIfInst (:classInstance(Box)) %35: uninit|classInstance(Box), type(uninit)
// CHECK-NEXT:  %37 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.identity#1]: uninit|object
// CHECK-NEXT:  %38 = ThrowIfInst (:object) %37: uninit|object, type(uninit)
// CHECK-NEXT:  %39 = CallInst [njsf] (:string) %38: object, %"identity 1#"(): functionCode((this: classInstance(Box), string) => string), true: boolean, empty: any, undefined: undefined, %36: classInstance(Box), "hello": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %39: string, [%VS1.b]: string
// CHECK-NEXT:  %41 = LoadFrameInst (:uninit|classInstance(Box)) %1: environment, [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:  %42 = ThrowIfInst (:classInstance(Box)) %41: uninit|classInstance(Box), type(uninit)
// CHECK-NEXT:  %43 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.identity]: uninit|object
// CHECK-NEXT:  %44 = ThrowIfInst (:object) %43: uninit|object, type(uninit)
// CHECK-NEXT:  %45 = CallInst [njsf] (:number) %44: object, %identity(): functionCode((this: classInstance(Box), number) => number), true: boolean, empty: any, undefined: undefined, %42: classInstance(Box), 42: uint31
// CHECK-NEXT:        StoreFrameInst %1: environment, %45: number, [%VS1.c]: number
// CHECK-NEXT:  %47 = LoadFrameInst (:uninit|classInstance(Box)) %1: environment, [%VS1.box]: uninit|classInstance(Box)
// CHECK-NEXT:  %48 = ThrowIfInst (:classInstance(Box)) %47: uninit|classInstance(Box), type(uninit)
// CHECK-NEXT:  %49 = LoadFrameInst (:uninit|object) %1: environment, [%VS1.identity#1]: uninit|object
// CHECK-NEXT:  %50 = ThrowIfInst (:object) %49: uninit|object, type(uninit)
// CHECK-NEXT:  %51 = CallInst [njsf] (:string) %50: object, %"identity 1#"(): functionCode((this: classInstance(Box), string) => string), true: boolean, empty: any, undefined: undefined, %48: classInstance(Box), "hello": string
// CHECK-NEXT:        StoreFrameInst %1: environment, %51: string, [%VS1.d]: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:base constructor Box(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(Box)) %<this>: classInstance(Box)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS2: any, %1: environment
// CHECK-NEXT:       PrStoreInst 0: uint31, %0: classInstance(Box), 0: uint31, "value": string, true: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [x: number]

// CHECK:function identity(x: number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS3.x]: number
// CHECK-NEXT:  %4 = LoadFrameInst (:number) %1: environment, [%VS3.x]: number
// CHECK-NEXT:       ReturnInst %4: number
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [x: string]

// CHECK:function "identity 1#"(x: string): string [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:string) %x: string
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: string, [%VS4.x]: string
// CHECK-NEXT:  %4 = LoadFrameInst (:string) %1: environment, [%VS4.x]: string
// CHECK-NEXT:       ReturnInst %4: string
// CHECK-NEXT:function_end
