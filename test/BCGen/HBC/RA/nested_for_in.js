/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -dump-ra -O %s | %FileCheckOrRegen %s --match-full-lines

var a = [];
var x = {};
var y = {}

for (var i=0 ; i < 3; ++i) {
  y = {}

  for (a[2] in x) {
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined|object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "a": string
// CHECK-NEXT:                 DeclareGlobalVarInst "x": string
// CHECK-NEXT:                 DeclareGlobalVarInst "y": string
// CHECK-NEXT:                 DeclareGlobalVarInst "i": string
// CHECK-NEXT:  {r2}      %4 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r0}      %5 = AllocArrayInst (:object) 0: number
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %5: object, {r2} %4: object, "a": string
// CHECK-NEXT:  {r0}      %7 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %7: object, {r2} %4: object, "x": string
// CHECK-NEXT:  {r0}      %9 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %9: object, {r2} %4: object, "y": string
// CHECK-NEXT:  {n0}     %11 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:                 StorePropertyLooseInst {n0} %11: number, {r2} %4: object, "i": string
// CHECK-NEXT:  {r0}     %13 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {n1}     %14 = LIRLoadConstInst (:number) 3: number
// CHECK-NEXT:  {np0}    %15 = BinaryLessThanInst (:boolean) {r0} %13: any, {n1} %14: number
// CHECK-NEXT:  {r0}     %16 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {n0}     %17 = LIRLoadConstInst (:number) 2: number
// CHECK-NEXT:  {r0}     %18 = MovInst (:undefined) {r0} %16: undefined
// CHECK-NEXT:                 CondBranchInst {np0} %15: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r0}     %20 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %20: object, {r2} %4: object, "y": string
// CHECK-NEXT:  {r4}     %22 = AllocStackInst (:any) $?anon_1_iter: any
// CHECK-NEXT:  {r3}     %23 = AllocStackInst (:any) $?anon_2_base: any
// CHECK-NEXT:  {n3}     %24 = AllocStackInst (:number) $?anon_3_idx: any
// CHECK-NEXT:  {n2}     %25 = AllocStackInst (:number) $?anon_4_size: any
// CHECK-NEXT:  {r1}     %26 = LoadPropertyInst (:any) {r2} %4: object, "x": string
// CHECK-NEXT:                 StoreStackInst {r1} %26: any, {r3} %23: any
// CHECK-NEXT:  {r1}     %28 = AllocStackInst (:any) $?anon_5_prop: any
// CHECK-NEXT:                 GetPNamesInst {r4} %22: any, {r3} %23: any, {n3} %24: number, {n2} %25: number, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r0}     %30 = PhiInst (:undefined|object) {r0} %18: undefined, %BB0, {r0} %36: object, %BB3
// CHECK-NEXT:                 ReturnInst {r0} %30: undefined|object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {r1}     %32 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {r1}     %33 = UnaryIncInst (:number|bigint) {r1} %32: any
// CHECK-NEXT:                 StorePropertyLooseInst {r1} %33: number|bigint, {r2} %4: object, "i": string
// CHECK-NEXT:  {r1}     %35 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {r0}     %36 = MovInst (:object) {r0} %20: object
// CHECK-NEXT:                 CmpBrLessThanInst {r1} %35: any, {n1} %14: number, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:                 GetNextPNameInst {r1} %28: any, {r3} %23: any, {n3} %24: number, {n2} %25: number, {r4} %22: any, %BB3, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {r6}     %39 = LoadStackInst (:any) {r1} %28: any
// CHECK-NEXT:  {r5}     %40 = LoadPropertyInst (:any) {r2} %4: object, "a": string
// CHECK-NEXT:                 StorePropertyLooseInst {r6} %39: any, {r5} %40: any, {n0} %17: number
// CHECK-NEXT:                 BranchInst %BB4
// CHECK-NEXT:function_end
