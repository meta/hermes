/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -Werror -O0 -typed -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

'use strict';

class C {
  method(): number {
    return 1;
  }
}

class D extends C {
  own(): number {
    return 2;
  }
}

// `.prototype` is a named property load on the constructor, and the method is
// then read directly from the resulting home object: no TypedLoadParentInst,
// because the home object is not the parent of itself. The IDZ check comes
// from the field type; home object slots are in fact always initialized.
C.prototype.method.call(new C());
D.prototype.method.call(new D());
D.prototype.own.call(new D());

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

// CHECK:scope %VS1 [exports: any, C: uninit|classConstructor(C), D: uninit|classConstructor(D), ?C.prototype: classInstance(), ?D.prototype: classInstance()]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:       StoreFrameInst %1: environment, uninit: uninit, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %6 = CreateFunctionInst (:classConstructor(C)) %1: environment, %VS1: any, %C(): functionCode((this: classInstance(C)) => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: classConstructor(C), [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((this: classInstance(C)) => number)) %1: environment, %VS1: any, %method(): functionCode((this: classInstance(C)) => number)
// CHECK-NEXT:  %9 = AllocTypedNonEnumObjectInst (:object) null: null, "method": string, %8: function((this: classInstance(C)) => number)
// CHECK-NEXT:  %10 = UnionNarrowTrustedInst (:classInstance()) %9: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %10: classInstance(), [%VS1.?C.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %10: classInstance(), %6: classConstructor(C), "prototype": string
// CHECK-NEXT:  %13 = LoadFrameInst (:uninit|classConstructor(C)) %1: environment, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %14 = ThrowIfInst (:classConstructor(C)) %13: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %15 = CreateFunctionInst (:classConstructor(D)) %1: environment, %VS1: any, %D(): functionCode((this: classInstance(D)) => undefined)
// CHECK-NEXT:        StoreFrameInst %1: environment, %15: classConstructor(D), [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %17 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?C.prototype]: classInstance()
// CHECK-NEXT:  %18 = UnionNarrowTrustedInst (:object) %17: classInstance()
// CHECK-NEXT:  %19 = PrLoadInst (:function((this: classInstance(C)) => number)) %18: object, 0: uint31, "method": string
// CHECK-NEXT:  %20 = CreateFunctionInst (:function((this: classInstance(D)) => number)) %1: environment, %VS1: any, %own(): functionCode((this: classInstance(D)) => number)
// CHECK-NEXT:  %21 = AllocTypedNonEnumObjectInst (:object) %18: object, "method": string, %19: function((this: classInstance(C)) => number), "own": string, %20: function((this: classInstance(D)) => number)
// CHECK-NEXT:  %22 = UnionNarrowTrustedInst (:classInstance()) %21: object
// CHECK-NEXT:        StoreFrameInst %1: environment, %22: classInstance(), [%VS1.?D.prototype]: classInstance()
// CHECK-NEXT:        StorePropertyStrictInst %22: classInstance(), %15: classConstructor(D), "prototype": string
// CHECK-NEXT:  %25 = LoadFrameInst (:uninit|classConstructor(C)) %1: environment, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %26 = ThrowIfInst (:classConstructor(C)) %25: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %27 = LoadPropertyInst (:classInstance()) %26: classConstructor(C), "prototype": string
// CHECK-NEXT:  %28 = PrLoadInst (:uninit|function((this: classInstance(C)) => number)) %27: classInstance(), 0: uint31, "method": string
// CHECK-NEXT:  %29 = ThrowIfInst (:function((this: classInstance(C)) => number)) %28: uninit|function((this: classInstance(C)) => number), type(uninit)
// CHECK-NEXT:  %30 = LoadFrameInst (:uninit|classConstructor(C)) %1: environment, [%VS1.C]: uninit|classConstructor(C)
// CHECK-NEXT:  %31 = ThrowIfInst (:classConstructor(C)) %30: uninit|classConstructor(C), type(uninit)
// CHECK-NEXT:  %32 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?C.prototype]: classInstance()
// CHECK-NEXT:  %33 = AllocTypedObjectInst (:object) %32: classInstance()
// CHECK-NEXT:  %34 = UnionNarrowTrustedInst (:classInstance(C)) %33: object
// CHECK-NEXT:  %35 = CallInst (:any) %29: function((this: classInstance(C)) => number), empty: any, false: boolean, empty: any, undefined: undefined, %34: classInstance(C)
// CHECK-NEXT:  %36 = CheckedTypeCastInst (:number) %35: any, type(number)
// CHECK-NEXT:  %37 = LoadFrameInst (:uninit|classConstructor(D)) %1: environment, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %38 = ThrowIfInst (:classConstructor(D)) %37: uninit|classConstructor(D), type(uninit)
// CHECK-NEXT:  %39 = LoadPropertyInst (:classInstance()) %38: classConstructor(D), "prototype": string
// CHECK-NEXT:  %40 = PrLoadInst (:uninit|function((this: classInstance(C)) => number)) %39: classInstance(), 0: uint31, "method": string
// CHECK-NEXT:  %41 = ThrowIfInst (:function((this: classInstance(C)) => number)) %40: uninit|function((this: classInstance(C)) => number), type(uninit)
// CHECK-NEXT:  %42 = LoadFrameInst (:uninit|classConstructor(D)) %1: environment, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %43 = ThrowIfInst (:classConstructor(D)) %42: uninit|classConstructor(D), type(uninit)
// CHECK-NEXT:  %44 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?D.prototype]: classInstance()
// CHECK-NEXT:  %45 = AllocTypedObjectInst (:object) %44: classInstance()
// CHECK-NEXT:  %46 = UnionNarrowTrustedInst (:classInstance(D)) %45: object
// CHECK-NEXT:  %47 = CallInst (:any) %43: classConstructor(D), %D(): functionCode((this: classInstance(D)) => undefined), true: boolean, empty: any, %43: classConstructor(D), %46: classInstance(D)
// CHECK-NEXT:  %48 = CallInst (:any) %41: function((this: classInstance(C)) => number), empty: any, false: boolean, empty: any, undefined: undefined, %46: classInstance(D)
// CHECK-NEXT:  %49 = CheckedTypeCastInst (:number) %48: any, type(number)
// CHECK-NEXT:  %50 = LoadFrameInst (:uninit|classConstructor(D)) %1: environment, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %51 = ThrowIfInst (:classConstructor(D)) %50: uninit|classConstructor(D), type(uninit)
// CHECK-NEXT:  %52 = LoadPropertyInst (:classInstance()) %51: classConstructor(D), "prototype": string
// CHECK-NEXT:  %53 = PrLoadInst (:uninit|function((this: classInstance(D)) => number)) %52: classInstance(), 1: uint31, "own": string
// CHECK-NEXT:  %54 = ThrowIfInst (:function((this: classInstance(D)) => number)) %53: uninit|function((this: classInstance(D)) => number), type(uninit)
// CHECK-NEXT:  %55 = LoadFrameInst (:uninit|classConstructor(D)) %1: environment, [%VS1.D]: uninit|classConstructor(D)
// CHECK-NEXT:  %56 = ThrowIfInst (:classConstructor(D)) %55: uninit|classConstructor(D), type(uninit)
// CHECK-NEXT:  %57 = LoadFrameInst (:classInstance()) %1: environment, [%VS1.?D.prototype]: classInstance()
// CHECK-NEXT:  %58 = AllocTypedObjectInst (:object) %57: classInstance()
// CHECK-NEXT:  %59 = UnionNarrowTrustedInst (:classInstance(D)) %58: object
// CHECK-NEXT:  %60 = CallInst (:any) %56: classConstructor(D), %D(): functionCode((this: classInstance(D)) => undefined), true: boolean, empty: any, %56: classConstructor(D), %59: classInstance(D)
// CHECK-NEXT:  %61 = CallInst (:any) %54: function((this: classInstance(D)) => number), empty: any, false: boolean, empty: any, undefined: undefined, %59: classInstance(D)
// CHECK-NEXT:  %62 = CheckedTypeCastInst (:number) %61: any, type(number)
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 []

// CHECK:function C(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 []

// CHECK:function method(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:       ReturnInst 1: uint31
// CHECK-NEXT:function_end

// CHECK:scope %VS4 []

// CHECK:function D(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS5 []

// CHECK:function own(): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS5: any, %0: environment
// CHECK-NEXT:       ReturnInst 2: uint31
// CHECK-NEXT:function_end
