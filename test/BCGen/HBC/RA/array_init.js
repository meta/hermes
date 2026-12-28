/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -dump-ra %s | %FileCheckOrRegen %s --match-full-lines

var const_array = [1, 2, 3, "a"];

var t = 1;

var exp_array = [t, 1, t + 1, 2, t + 3];

var elision_array = [,,,"b"];

var const_then_elision_array = [1, 2, 3,,,"b"];

var exp_then_elision_array = [1, 2, t, t + 1,,,"b"];

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "const_array": string
// CHECK-NEXT:                 DeclareGlobalVarInst "t": string
// CHECK-NEXT:                 DeclareGlobalVarInst "exp_array": string
// CHECK-NEXT:                 DeclareGlobalVarInst "elision_array": string
// CHECK-NEXT:                 DeclareGlobalVarInst "const_then_elision_array": string
// CHECK-NEXT:                 DeclareGlobalVarInst "exp_then_elision_array": string
// CHECK-NEXT:  {r1}      %6 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r0}      %7 = AllocArrayInst (:object) 4: uint31, 1: uint31, 2: uint31, 3: uint31, "a": string
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %7: object, {r1} %6: object, "const_array": string
// CHECK-NEXT:  {n0}      %9 = LIRLoadConstInst (:uint31) 1: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {n0} %9: uint31, {r1} %6: object, "t": string
// CHECK-NEXT:  {r2}     %11 = LoadPropertyInst (:any) {r1} %6: object, "t": string
// CHECK-NEXT:  {r0}     %12 = AllocArrayInst (:object) 5: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %11: any, {r0} %12: object, 0: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {n0} %9: uint31, {r0} %12: object, 1: uint31
// CHECK-NEXT:  {r2}     %15 = LoadPropertyInst (:any) {r1} %6: object, "t": string
// CHECK-NEXT:  {r2}     %16 = BinaryAddInst (:string|number) {r2} %15: any, {n0} %9: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %16: string|number, {r0} %12: object, 2: uint31
// CHECK-NEXT:  {n1}     %18 = LIRLoadConstInst (:uint31) 2: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {n1} %18: uint31, {r0} %12: object, 3: uint31
// CHECK-NEXT:  {r2}     %20 = LoadPropertyInst (:any) {r1} %6: object, "t": string
// CHECK-NEXT:  {n1}     %21 = LIRLoadConstInst (:uint31) 3: uint31
// CHECK-NEXT:  {r2}     %22 = BinaryAddInst (:string|number) {r2} %20: any, {n1} %21: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %22: string|number, {r0} %12: object, 4: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %12: object, {r1} %6: object, "exp_array": string
// CHECK-NEXT:  {r0}     %25 = AllocArrayInst (:object) 4: uint31
// CHECK-NEXT:  {r2}     %26 = LIRLoadConstInst (:string) "b": string
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %26: string, {r0} %25: object, 3: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %25: object, {r1} %6: object, "elision_array": string
// CHECK-NEXT:  {r0}     %29 = AllocArrayInst (:object) 6: uint31, 1: uint31, 2: uint31, 3: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %26: string, {r0} %29: object, 5: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %29: object, {r1} %6: object, "const_then_elision_array": string
// CHECK-NEXT:  {r3}     %32 = LoadPropertyInst (:any) {r1} %6: object, "t": string
// CHECK-NEXT:  {r0}     %33 = AllocArrayInst (:object) 7: uint31, 1: uint31, 2: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r3} %32: any, {r0} %33: object, 2: uint31
// CHECK-NEXT:  {r3}     %35 = LoadPropertyInst (:any) {r1} %6: object, "t": string
// CHECK-NEXT:  {r3}     %36 = BinaryAddInst (:string|number) {r3} %35: any, {n0} %9: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r3} %36: string|number, {r0} %33: object, 3: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r2} %26: string, {r0} %33: object, 6: uint31
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %33: object, {r1} %6: object, "exp_then_elision_array": string
// CHECK-NEXT:  {np0}    %40 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 ReturnInst {np0} %40: undefined
// CHECK-NEXT:function_end
