/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -dump-ir %s | %FileCheckOrRegen %s --match-full-lines

// Check optimization of chained casts.

class Cls {
    next: ?Cls;
}

function next (ptr: ?Cls): Cls {
    return ((((ptr: any): Cls).next : any): Cls);
}

exports.next = next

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
// CHECK-NEXT:  %20 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %21 = UnionNarrowTrustedInst (:exactObject()) %20: object
// CHECK-NEXT:  %22 = CreateFunctionInst (:function((undefined|null|classInstance(Cls)) => classInstance(Cls))) empty: any, empty: any, %next(): functionCode((undefined|null|classInstance(Cls)) => classInstance(Cls))
// CHECK-NEXT:  %23 = CreateFunctionInst (:function((this: classInstance(Cls)) => undefined)) empty: any, empty: any, %Cls(): functionCode((this: classInstance(Cls)) => undefined)
// CHECK-NEXT:  %24 = AllocTypedNonEnumObjectInst (:object) null: null
// CHECK-NEXT:  %25 = UnionNarrowTrustedInst (:classInstance()) %24: object
// CHECK-NEXT:        StorePropertyStrictInst %25: classInstance(), %23: function((this: classInstance(Cls)) => undefined), "prototype": string
// CHECK-NEXT:        StorePropertyStrictInst %22: function((undefined|null|classInstance(Cls)) => classInstance(Cls)), %21: exactObject(), "next": string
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

// CHECK:function next(ptr: undefined|null|classInstance(Cls)): classInstance(Cls) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:undefined|null|classInstance(Cls)) %ptr: undefined|null|classInstance(Cls)
// CHECK-NEXT:  %1 = CheckedTypeCastInst (:classInstance(Cls)) %0: undefined|null|classInstance(Cls), type(classInstance(Cls))
// CHECK-NEXT:  %2 = PrLoadInst (:undefined|null|classInstance(Cls)) %1: classInstance(Cls), 0: number, "next": string
// CHECK-NEXT:  %3 = CheckedTypeCastInst (:classInstance(Cls)) %2: undefined|null|classInstance(Cls), type(classInstance(Cls))
// CHECK-NEXT:       ReturnInst %3: classInstance(Cls)
// CHECK-NEXT:function_end

// CHECK:function Cls(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
