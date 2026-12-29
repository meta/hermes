/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -dump-ra %s | %FileCheckOrRegen --match-full-lines %s
// Mov elimination incorrectly eliminated a mov in this case.

function fib(n) {
  var f0 = 0, f1 = 1;
  for (; n > 0; n = n -1) {
	var f2 = f0 + f1;
	f0 = f1; f1 = f2;
  }
  return f0;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "fib": string
// CHECK-NEXT:  {r1}      %1 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %3 = CreateFunctionInst (:untypedFunction) {np0} %2: undefined, empty: any, %fib(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %3: untypedFunction, {r1} %1: object, "fib": string
// CHECK-NEXT:                 ReturnInst {np0} %2: undefined
// CHECK-NEXT:function_end

// CHECK:function fib(n: any): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  {n3}      %1 = LIRLoadConstInst (:uint31) 1: uint31
// CHECK-NEXT:  {n2}      %2 = LIRLoadConstInst (:uint31) 0: uint31
// CHECK-NEXT:  {n1}      %3 = MovInst (:uint31) {n3} %1: uint31
// CHECK-NEXT:  {n0}      %4 = MovInst (:uint31) {n2} %2: uint31
// CHECK-NEXT:  {r0}      %5 = MovInst (:any) {r0} %0: any
// CHECK-NEXT:  {n0}      %6 = MovInst (:uint31) {n0} %4: uint31
// CHECK-NEXT:                 CmpBrGreaterThanInst {r0} %5: any, {n0} %6: uint31, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n1}      %8 = PhiInst (:number) {n1} %3: uint31, %BB0, {n1} %14: number, %BB1
// CHECK-NEXT:  {n0}      %9 = PhiInst (:number) {n0} %4: uint31, %BB0, {n0} %15: number, %BB1
// CHECK-NEXT:  {r0}     %10 = PhiInst (:any) {r0} %5: any, %BB0, {r0} %17: number, %BB1
// CHECK-NEXT:  {n4}     %11 = FAddInst (:number) {n0} %9: number, {n1} %8: number
// CHECK-NEXT:  {r0}     %12 = BinarySubtractInst (:number) {r0} %10: any, {n3} %1: uint31
// CHECK-NEXT:  {n0}     %13 = MovInst (:number) {n1} %8: number
// CHECK-NEXT:  {n1}     %14 = MovInst (:number) {n4} %11: number
// CHECK-NEXT:  {n0}     %15 = MovInst (:number) {n0} %13: number
// CHECK-NEXT:  {n0}     %16 = MovInst (:number) {n0} %15: number
// CHECK-NEXT:  {r0}     %17 = MovInst (:number) {r0} %12: number
// CHECK-NEXT:                 HBCFCmpBrGreaterThanInst {r0} %17: number, {n2} %2: uint31, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {n0}     %19 = PhiInst (:number) {n0} %6: uint31, %BB0, {n0} %16: number, %BB1
// CHECK-NEXT:                 ReturnInst {n0} %19: number
// CHECK-NEXT:function_end
