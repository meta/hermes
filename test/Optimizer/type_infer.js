/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines

// Make sure we can remove all trampolines from our code.

function sink() {}

function test_one(x,y) {
  var sink = x;

  sink(x + 2);

  sink(2 + 2);

  sink(x * 2 + x * 2);

  sink((x|0) + (x|0));

  sink("hi" + "bye");

  sink(x + y);

  sink("hi" + y);

  sink(null + null);

  sink({} + {});

  sink(undefined + undefined);
}

function test_unary(x) {
  var sk = sink;
  var y = x;

  sk(void x); // Undef
  sk(!x);     // bool
  sk(y++);    // number
  sk(typeof(x)); // string

}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "sink": string
// CHECK-NEXT:       DeclareGlobalVarInst "test_one": string
// CHECK-NEXT:       DeclareGlobalVarInst "test_unary": string
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %sink(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %3: untypedFunction, globalObject: object, "sink": string
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_one(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %5: untypedFunction, globalObject: object, "test_one": string
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_unary(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %7: untypedFunction, globalObject: object, "test_unary": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function sink(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test_one(x: any, y: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  %2 = BinaryAddInst (:string|number) %0: any, 2: uint31
// CHECK-NEXT:  %3 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: string|number
// CHECK-NEXT:  %4 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 4: uint31
// CHECK-NEXT:  %5 = BinaryMultiplyInst (:number) %0: any, 2: uint31
// CHECK-NEXT:  %6 = BinaryMultiplyInst (:number) %0: any, 2: uint31
// CHECK-NEXT:  %7 = FAddInst (:number) %5: number, %6: number
// CHECK-NEXT:  %8 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %7: number
// CHECK-NEXT:  %9 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:  %10 = AsInt32Inst (:int32) %0: any
// CHECK-NEXT:  %11 = FAddInst (:number) %9: int32, %10: int32
// CHECK-NEXT:  %12 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %11: number
// CHECK-NEXT:  %13 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, "hibye": string
// CHECK-NEXT:  %14 = BinaryAddInst (:string|number|bigint) %0: any, %1: any
// CHECK-NEXT:  %15 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %14: string|number|bigint
// CHECK-NEXT:  %16 = BinaryAddInst (:string) "hi": string, %1: any
// CHECK-NEXT:  %17 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %16: string
// CHECK-NEXT:  %18 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: uint31
// CHECK-NEXT:  %19 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %20 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:  %21 = BinaryAddInst (:string|number|bigint) %19: object, %20: object
// CHECK-NEXT:  %22 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %21: string|number|bigint
// CHECK-NEXT:  %23 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, NaN: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test_unary(x: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  %1 = LoadPropertyInst (:any) globalObject: object, "sink": string
// CHECK-NEXT:  %2 = UnaryVoidInst (:undefined) %0: any
// CHECK-NEXT:  %3 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: undefined
// CHECK-NEXT:  %4 = UnaryBangInst (:boolean) %0: any
// CHECK-NEXT:  %5 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %4: boolean
// CHECK-NEXT:  %6 = AsNumericInst (:number|bigint) %0: any
// CHECK-NEXT:  %7 = UnaryIncInst (:number|bigint) %6: number|bigint
// CHECK-NEXT:  %8 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: number|bigint
// CHECK-NEXT:  %9 = TypeOfInst (:string) %0: any
// CHECK-NEXT:  %10 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %9: string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end
