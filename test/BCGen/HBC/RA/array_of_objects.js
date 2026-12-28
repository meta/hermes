/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -dump-ra -O -target=HBC %s | %FileCheckOrRegen %s --match-full-lines
var arr = [{a: 1}, {b: 2}, {c: 3}, {d: 4}];

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "arr": string
// CHECK-NEXT:  {r1}      %1 = AllocArrayInst (:object) 4: uint31
// CHECK-NEXT:  {r0}      %2 = LIRAllocObjectFromBufferInst (:object) empty: any, "a": string, 1: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r0} %2: object, {r1} %1: object, 0: uint31
// CHECK-NEXT:  {r0}      %4 = LIRAllocObjectFromBufferInst (:object) empty: any, "b": string, 2: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r0} %4: object, {r1} %1: object, 1: uint31
// CHECK-NEXT:  {r0}      %6 = LIRAllocObjectFromBufferInst (:object) empty: any, "c": string, 3: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r0} %6: object, {r1} %1: object, 2: uint31
// CHECK-NEXT:  {r0}      %8 = LIRAllocObjectFromBufferInst (:object) empty: any, "d": string, 4: uint31
// CHECK-NEXT:                 DefineOwnInDenseArrayInst {r0} %8: object, {r1} %1: object, 3: uint31
// CHECK-NEXT:  {r0}     %10 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:                 StorePropertyLooseInst {r1} %1: object, {r0} %10: object, "arr": string
// CHECK-NEXT:  {np0}    %12 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 ReturnInst {np0} %12: undefined
// CHECK-NEXT:function_end
