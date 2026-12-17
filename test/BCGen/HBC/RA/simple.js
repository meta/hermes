/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -dump-ra -O %s | %FileCheckOrRegen %s --match-full-lines

function main(x, y, z) {

  var sum = 3;
  for (var i = 0; i < 10; i++) {
    sum += (x + i) * (y + i);
  }

  return sum;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "main": string
// CHECK-NEXT:  {r1}      %1 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %3 = CreateFunctionInst (:untypedFunction) {np0} %2: undefined, empty: any, %main(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %3: untypedFunction, {r1} %1: object, "main": string
// CHECK-NEXT:                 ReturnInst {np0} %2: undefined
// CHECK-NEXT:function_end

// CHECK:function main(x: any, y: any, z: any): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r1}      %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  {r0}      %1 = LoadParamInst (:any) %y: any
// CHECK-NEXT:  {n3}      %2 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:  {n0}      %3 = LIRLoadConstInst (:number) 3: number
// CHECK-NEXT:  {n2}      %4 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  {n1}      %5 = LIRLoadConstInst (:number) 10: number
// CHECK-NEXT:  {n3}      %6 = MovInst (:number) {n3} %2: number
// CHECK-NEXT:  {n0}      %7 = MovInst (:number) {n0} %3: number
// CHECK-NEXT:                 BranchInst %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n3}      %9 = PhiInst (:number) {n3} %6: number, %BB0, {n3} %17: number, %BB1
// CHECK-NEXT:  {n0}     %10 = PhiInst (:number) {n0} %7: number, %BB0, {n0} %16: number, %BB1
// CHECK-NEXT:  {r3}     %11 = BinaryAddInst (:string|number) {r1} %0: any, {n3} %9: number
// CHECK-NEXT:  {r2}     %12 = BinaryAddInst (:string|number) {r0} %1: any, {n3} %9: number
// CHECK-NEXT:  {n4}     %13 = BinaryMultiplyInst (:number) {r3} %11: string|number, {r2} %12: string|number
// CHECK-NEXT:  {n0}     %14 = FAddInst (:number) {n0} %10: number, {n4} %13: number
// CHECK-NEXT:  {n3}     %15 = FAddInst (:number) {n3} %9: number, {n2} %4: number
// CHECK-NEXT:  {n0}     %16 = MovInst (:number) {n0} %14: number
// CHECK-NEXT:  {n3}     %17 = MovInst (:number) {n3} %15: number
// CHECK-NEXT:                 HBCFCmpBrLessThanInst {n3} %17: number, {n1} %5: number, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:                 ReturnInst {n0} %14: number
// CHECK-NEXT:function_end
