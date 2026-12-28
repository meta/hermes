/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -Werror -O0 -fno-inline -typed -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

'use strict';

class C {
  override(): number {
    return 1;
  }
  override2(x: number): number|string {
    return 1;
  }
}

class D extends C {
  constructor() {
    'use strict'
    super();
  }
  override(): number {
    return 2;
  }
  override2(x: number|string): number {
    return 2;
  }
}

function foo(c: C, d: D){
  c.override();
  d.override();
}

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

// CHECK:scope %VS1 [exports: any, C: uninit|classConstructor(C), D: uninit|classConstructor(D), foo: function((classInstance(C), classInstance(D)) => any), ?C.prototype: classInstance(), ?D.prototype: classInstance()]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %6 = CreateFunctionInst (:function((classInstance(C), classInstance(D)) => any)) %1: environment, %VS1: any, %foo(): functionCode((classInstance(C), classInstance(D)) => any)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: function((classInstance(C), classInstance(D)) => any), [%VS1.foo]: function((classInstance(C), classInstance(D)) => any)
// CHECK-NEXT:  %8 = CreateFunctionInst (:classConstructor(C)) %1: environment, %VS1: any, %C(): functionCode((this: classInstance(C)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %8: classConstructor(C), [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %10 = CreateFunctionInst (:function((this: classInstance(C)) => number)) %1: environment, %VS1: any, %override(): functionCode((this: classInstance(C)) => number)
// CHECK-NEXT:  %11 = CreateFunctionInst (:function((this: classInstance(C), number) => string|number)) %1: environment, %VS1: any, %override2(): functionCode((this: classInstance(C), number) => string|number)
// CHECK-NEXT:  %12 = AllocTypedNonEnumObjectInst (:object) null: null, "override": string, %10: function((this: classInstance(C)) => number), "override2": string, %11: function((this: classInstance(C), number) => string|number)
// CHECK-NEXT:  %13 = UnionNarrowTrustedInst (:classInstance()) %12: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %13: classInstance(), [%VS1.?C.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %13: classInstance(), %8: classConstructor(C), "prototype": string
// CHECK-NEXT:  %16 = LoadFrameInst (:uninit|classConstructor(C)) %1: environment, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %17 = ThrowIfInst (:classConstructor(C)) %16: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %18 = CreateFunctionInst (:classConstructor(D)) %1: environment, %VS1: any, %D(): functionCode((this: classInstance(D)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %18: classConstructor(D), [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %20 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?C.prototype]: classInstance()
// CHECK-NEXT:  %21 = UnionNarrowTrustedInst (:object) %20: classInstance()
// CHECK-NEXT:  %22 = CreateFunctionInst (:function((this: classInstance(D)) => number)) %1: environment, %VS1: any, %"override 1#"(): functionCode((this: classInstance(D)) => number)
// CHECK-NEXT:  %23 = CreateFunctionInst (:function((this: classInstance(D), string|number) => number)) %1: environment, %VS1: any, %"override2 1#"(): functionCode((this: classInstance(D), string|number) => number)
// CHECK-NEXT:  %24 = AllocTypedNonEnumObjectInst (:object) %21: object, "override": string, %22: function((this: classInstance(D)) => number), "override2": string, %23: function((this: classInstance(D), string|number) => number)
// CHECK-NEXT:  %25 = UnionNarrowTrustedInst (:classInstance()) %24: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %25: classInstance(), [%VS1.?D.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %25: classInstance(), %18: classConstructor(D), "prototype": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [c: classInstance(C), d: classInstance(D)]

// CHECK:function foo(c: classInstance(C), d: classInstance(D)): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:classInstance(C)) %c: classInstance(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: classInstance(C), [%VS2.c]: classInstance(C)
// CHECK-NEXT:  %4 = LoadParamInst (:classInstance(D)) %d: classInstance(D)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: classInstance(D), [%VS2.d]: classInstance(D)
// CHECK-NEXT:  %6 = LoadFrameInst (:classInstance(C)) %1: environment, [%VS2.c]: classInstance(C)
// CHECK-NEXT:  %7 = TypedLoadParentInst (:object) %6: classInstance(C)
// CHECK-NEXT:  %8 = PrLoadInst (:function((this: classInstance(C)) => number)) %7: object, 0: uint31, "override": string
// CHECK-NEXT:  %9 = CallInst [njsf] (:number) %8: function((this: classInstance(C)) => number), empty: any, false: boolean, empty: any, undefined: undefined, %6: classInstance(C)
// CHECK-NEXT:  %10 = LoadFrameInst (:classInstance(D)) %1: environment, [%VS2.d]: classInstance(D)
// CHECK-NEXT:  %11 = TypedLoadParentInst (:object) %10: classInstance(D)
// CHECK-NEXT:  %12 = PrLoadInst (:function((this: classInstance(D)) => number)) %11: object, 0: uint31, "override": string
// CHECK-NEXT:  %13 = CallInst [njsf] (:number) %12: function((this: classInstance(D)) => number), %"override 1#"(): functionCode((this: classInstance(D)) => number), true: boolean, empty: any, undefined: undefined, %10: classInstance(D)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 []

// CHECK:function C(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS4 []

// CHECK:function override(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:       ReturnInst 1: uint31
// CHECK-NEXT:function_end

// CHECK:scope %VS5 [x: number]

// CHECK:function override2(x: number): string|number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS5.x]: number
// CHECK-NEXT:       ReturnInst 1: uint31
// CHECK-NEXT:function_end

// CHECK:scope %VS6 []

// CHECK:derived constructor D(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(D)) %<this>: classInstance(D)
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS6: any, %1: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:uninit|classConstructor(C)) %1: environment, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %4 = ThrowIfInst (:classConstructor(C)) %3: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %5 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %6 = CallInst (:any) %4: classConstructor(C), empty: any, false: boolean, empty: any, %5: object, %0: classInstance(D)
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS7 []

// CHECK:function "override 1#"(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS7: any, %0: environment
// CHECK-NEXT:       ReturnInst 2: uint31
// CHECK-NEXT:function_end

// CHECK:scope %VS8 [x: string|number]

// CHECK:function "override2 1#"(x: string|number): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:string|number) %x: string|number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: string|number, [%VS8.x]: string|number
// CHECK-NEXT:       ReturnInst 2: uint31
// CHECK-NEXT:function_end
