/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines

// Verify that arithmetic operations with a BigInt operand and non-BigInt
// operand (except adds) are not DCE-d, because that would throw a runtime
// exception. f3 to f6 are not DCE-d either: the result of joining strings can
// be too long, and converting a string can create a BigInt that is too large.

function f1_throws() { 1n << 1; }
function f2_throws() { 1n + 1; }
function f3_ok() { "a" + 1n; }
function f4_ok() { 1n + "a"; }
function f5_ok() { 1n < "a"; }
function f6_ok() { "a" >= 1n; }
function f7_ok() { 1 >= 1n; }
function f8_ok() { 1 * "a"; }
// The result is never larger than the operands.
function f9_ok() { ~1n; }
function f10_ok() { 1n & 2n; }

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "f1_throws": string
// CHECK-NEXT:       DeclareGlobalVarInst "f2_throws": string
// CHECK-NEXT:       DeclareGlobalVarInst "f3_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f4_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f5_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f6_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f7_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f8_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f9_ok": string
// CHECK-NEXT:       DeclareGlobalVarInst "f10_ok": string
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f1_throws(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %10: untypedFunction, globalObject: object, "f1_throws": string
// CHECK-NEXT:  %12 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f2_throws(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %12: untypedFunction, globalObject: object, "f2_throws": string
// CHECK-NEXT:  %14 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f3_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %14: untypedFunction, globalObject: object, "f3_ok": string
// CHECK-NEXT:  %16 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f4_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %16: untypedFunction, globalObject: object, "f4_ok": string
// CHECK-NEXT:  %18 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f5_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %18: untypedFunction, globalObject: object, "f5_ok": string
// CHECK-NEXT:  %20 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f6_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %20: untypedFunction, globalObject: object, "f6_ok": string
// CHECK-NEXT:  %22 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f7_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %22: untypedFunction, globalObject: object, "f7_ok": string
// CHECK-NEXT:  %24 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f8_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %24: untypedFunction, globalObject: object, "f8_ok": string
// CHECK-NEXT:  %26 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f9_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %26: untypedFunction, globalObject: object, "f9_ok": string
// CHECK-NEXT:  %28 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %f10_ok(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %28: untypedFunction, globalObject: object, "f10_ok": string
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f1_throws(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryLeftShiftInst (:int32) 1: bigint, 1: uint31
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f2_throws(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryAddInst (:number) 1: bigint, 1: uint31
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f3_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryAddInst (:string) "a": string, 1: bigint
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f4_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryAddInst (:string) 1: bigint, "a": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f5_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryLessThanInst (:boolean) 1: bigint, "a": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f6_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = BinaryGreaterThanOrEqualInst (:boolean) "a": string, 1: bigint
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f7_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f8_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f9_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function f10_ok(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end
