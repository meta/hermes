/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

class TestClass {
  myName: string;
  constructor(name: string) {
    this.myName = name;
  }
}
function writeTomyName(target, value) {
  target.myName = value;
}
const testObject = new TestClass("Dracula ");
writeTomyName(testObject, "Wolf Man");

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:function((this: array(string)) => undefined)) empty: any, empty: any, %Array(): functionCode((this: array(string)) => undefined)
// CHECK-NEXT:  %1 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %2 = UnionNarrowTrustedInst (:classInstance()) %1: object
// CHECK-NEXT:       StorePropertyStrictInst %2: classInstance(), %0: function((this: array(string)) => undefined), "prototype": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:function((this: array(any)) => undefined)) empty: any, empty: any, %"Array 1#"(): functionCode((this: array(any)) => undefined)
// CHECK-NEXT:  %5 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %6 = UnionNarrowTrustedInst (:classInstance()) %5: object
// CHECK-NEXT:       StorePropertyStrictInst %6: classInstance(), %4: function((this: array(any)) => undefined), "prototype": string
// CHECK-NEXT:  %8 = CreateFunctionInst (:function((this: array(tuple(string, any))) => undefined)) empty: any, empty: any, %"Array 2#"(): functionCode((this: array(tuple(string, any))) => undefined)
// CHECK-NEXT:  %9 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %10 = UnionNarrowTrustedInst (:classInstance()) %9: object
// CHECK-NEXT:        StorePropertyStrictInst %10: classInstance(), %8: function((this: array(tuple(string, any))) => undefined), "prototype": string
// CHECK-NEXT:  %12 = CreateFunctionInst (:function((this: classInstance(Symbol)) => undefined)) empty: any, empty: any, %Symbol(): functionCode((this: classInstance(Symbol)) => undefined)
// CHECK-NEXT:  %13 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %14 = UnionNarrowTrustedInst (:classInstance()) %13: object
// CHECK-NEXT:        StorePropertyStrictInst %14: classInstance(), %12: function((this: classInstance(Symbol)) => undefined), "prototype": string
// CHECK-NEXT:  %16 = CreateFunctionInst (:function((this: classInstance(Object)) => undefined)) empty: any, empty: any, %Object(): functionCode((this: classInstance(Object)) => undefined)
// CHECK-NEXT:  %17 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %18 = UnionNarrowTrustedInst (:classInstance()) %17: object
// CHECK-NEXT:        StorePropertyStrictInst %18: classInstance(), %16: function((this: classInstance(Object)) => undefined), "prototype": string
// CHECK-NEXT:  %20 = CreateFunctionInst (:function((this: classInstance(TestClass), string) => undefined)) empty: any, empty: any, %TestClass(): functionCode((this: classInstance(TestClass), string) => undefined)
// CHECK-NEXT:  %21 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %22 = UnionNarrowTrustedInst (:classInstance()) %21: object
// CHECK-NEXT:        StorePropertyStrictInst %22: classInstance(), %20: function((this: classInstance(TestClass), string) => undefined), "prototype": string
// CHECK-NEXT:  %24 = AllocTypedObjectInst (:object) %22: classInstance(), "myName": string, "": string
// CHECK-NEXT:  %25 = UnionNarrowTrustedInst (:classInstance(TestClass)) %24: object
// CHECK-NEXT:        PrStoreInst "Dracula ": string, %25: classInstance(TestClass), 0: number, "myName": string, false: boolean
// CHECK-NEXT:        StorePropertyStrictInst "Wolf Man": string, %25: classInstance(TestClass), "myName": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function Array(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function "Array 1#"(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function "Array 2#"(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:base constructor Symbol(): undefined [typed,noReturn]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "TypeError": string
// CHECK-NEXT:  %1 = CreateThisInst (:undefined|object) %0: any, %0: any, empty: any
// CHECK-NEXT:  %2 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, %0: any, %1: undefined|object, "Symbol is not a constructor": string
// CHECK-NEXT:  %3 = GetConstructedObjectInst (:object) %1: undefined|object, %2: any
// CHECK-NEXT:       ThrowInst %3: object
// CHECK-NEXT:function_end

// CHECK:function Object(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:base constructor TestClass(name: string): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:classInstance(TestClass)) %<this>: classInstance(TestClass)
// CHECK-NEXT:  %1 = LoadParamInst (:string) %name: string
// CHECK-NEXT:       PrStoreInst %1: string, %0: classInstance(TestClass), 0: number, "myName": string, false: boolean
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
