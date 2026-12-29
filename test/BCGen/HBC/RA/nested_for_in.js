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
// CHECK-NEXT:  {r0}      %5 = AllocArrayInst (:object) 0: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %5: object, {r2} %4: object, "a": string
// CHECK-NEXT:  {r0}      %7 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %7: object, {r2} %4: object, "x": string
// CHECK-NEXT:  {r0}      %9 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %9: object, {r2} %4: object, "y": string
// CHECK-NEXT:  {n0}     %11 = LIRLoadConstInst (:uint31) 0: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {n0} %11: uint31, {r2} %4: object, "i": string
// CHECK-NEXT:  {r1}     %13 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {r0}     %14 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {n1}     %15 = LIRLoadConstInst (:uint31) 3: uint31
// CHECK-NEXT:  {n0}     %16 = LIRLoadConstInst (:uint31) 2: uint31
// CHECK-NEXT:  {r0}     %17 = MovInst (:undefined) {r0} %14: undefined
// CHECK-NEXT:                 CmpBrLessThanInst {r1} %13: any, {n1} %15: uint31, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r0}     %19 = AllocObjectLiteralInst (:object) empty: any
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %19: object, {r2} %4: object, "y": string
// CHECK-NEXT:  {r4}     %21 = AllocStackInst (:any) $?anon_1_iter: any
// CHECK-NEXT:  {r3}     %22 = AllocStackInst (:any) $?anon_2_base: any
// CHECK-NEXT:  {n3}     %23 = AllocStackInst (:number) $?anon_3_idx: any
// CHECK-NEXT:  {n2}     %24 = AllocStackInst (:number) $?anon_4_size: any
// CHECK-NEXT:  {r1}     %25 = LoadPropertyInst (:any) {r2} %4: object, "x": string
// CHECK-NEXT:                 StoreStackInst {r1} %25: any, {r3} %22: any
// CHECK-NEXT:  {r1}     %27 = AllocStackInst (:any) $?anon_5_prop: any
// CHECK-NEXT:                 GetPNamesInst {r4} %21: any, {r3} %22: any, {n3} %23: number, {n2} %24: number, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r0}     %29 = PhiInst (:undefined|object) {r0} %17: undefined, %BB0, {r0} %35: object, %BB3
// CHECK-NEXT:                 ReturnInst {r0} %29: undefined|object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {r1}     %31 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {r1}     %32 = UnaryIncInst (:number|bigint) {r1} %31: any
// CHECK-NEXT:                 StorePropertyLooseInst {r1} %32: number|bigint, {r2} %4: object, "i": string
// CHECK-NEXT:  {r1}     %34 = LoadPropertyInst (:any) {r2} %4: object, "i": string
// CHECK-NEXT:  {r0}     %35 = MovInst (:object) {r0} %19: object
// CHECK-NEXT:                 CmpBrLessThanInst {r1} %34: any, {n1} %15: uint31, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:                 GetNextPNameInst {r1} %27: any, {r3} %22: any, {n3} %23: number, {n2} %24: number, {r4} %21: any, %BB3, %BB5
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {r6}     %38 = LoadStackInst (:any) {r1} %27: any
// CHECK-NEXT:  {r5}     %39 = LoadPropertyInst (:any) {r2} %4: object, "a": string
// CHECK-NEXT:                 StorePropertyLooseInst {r6} %38: any, {r5} %39: any, {n0} %16: uint31
// CHECK-NEXT:                 BranchInst %BB4
// CHECK-NEXT:function_end
