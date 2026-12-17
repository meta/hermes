/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -target=HBC -dump-ra -O %s | %FileCheckOrRegen --match-full-lines %s

function count() {
  return arguments.length;
}

function select(x) {
  return arguments[x+1];
}

function build() {
  return arguments;
}

function buffalobuffalo() {
  if(arguments) {
    return arguments + arguments;
  }
  return arguments;
}

function check_phi_handling(x) {
  return x ? [1] : arguments;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "count": string
// CHECK-NEXT:                 DeclareGlobalVarInst "select": string
// CHECK-NEXT:                 DeclareGlobalVarInst "build": string
// CHECK-NEXT:                 DeclareGlobalVarInst "buffalobuffalo": string
// CHECK-NEXT:                 DeclareGlobalVarInst "check_phi_handling": string
// CHECK-NEXT:  {r1}      %5 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %6 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %7 = CreateFunctionInst (:untypedFunction) {np0} %6: undefined, empty: any, %count(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %7: untypedFunction, {r1} %5: object, "count": string
// CHECK-NEXT:  {r0}      %9 = CreateFunctionInst (:untypedFunction) {np0} %6: undefined, empty: any, %select(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %9: untypedFunction, {r1} %5: object, "select": string
// CHECK-NEXT:  {r0}     %11 = CreateFunctionInst (:untypedFunction) {np0} %6: undefined, empty: any, %build(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %11: untypedFunction, {r1} %5: object, "build": string
// CHECK-NEXT:  {r0}     %13 = CreateFunctionInst (:untypedFunction) {np0} %6: undefined, empty: any, %buffalobuffalo(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %13: untypedFunction, {r1} %5: object, "buffalobuffalo": string
// CHECK-NEXT:  {r0}     %15 = CreateFunctionInst (:untypedFunction) {np0} %6: undefined, empty: any, %check_phi_handling(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %15: untypedFunction, {r1} %5: object, "check_phi_handling": string
// CHECK-NEXT:                 ReturnInst {np0} %6: undefined
// CHECK-NEXT:function_end

// CHECK:function count(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 StoreStackInst {np0} %1: undefined, {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %3 = LoadStackInst (:undefined|object) {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %4 = LIRGetArgumentsLengthInst (:any) {r0} %3: undefined|object
// CHECK-NEXT:                 ReturnInst {r0} %4: any
// CHECK-NEXT:function_end

// CHECK:function select(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r1}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 StoreStackInst {np0} %1: undefined, {r1} %0: undefined|object
// CHECK-NEXT:  {n0}      %3 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  {r0}      %4 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  {r0}      %5 = BinaryAddInst (:string|number) {r0} %4: any, {n0} %3: number
// CHECK-NEXT:  {r0}      %6 = LIRGetArgumentsPropByValLooseInst (:any) {r0} %5: string|number, {r1} %0: undefined|object
// CHECK-NEXT:                 ReturnInst {r0} %6: any
// CHECK-NEXT:function_end

// CHECK:function build(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 StoreStackInst {np0} %1: undefined, {r0} %0: undefined|object
// CHECK-NEXT:                 LIRReifyArgumentsLooseInst {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %4 = LoadStackInst (:undefined|object) {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %5 = UnionNarrowTrustedInst (:object) {r0} %4: undefined|object
// CHECK-NEXT:                 ReturnInst {r0} %5: object
// CHECK-NEXT:function_end

// CHECK:function buffalobuffalo(): string|number|bigint
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 StoreStackInst {np0} %1: undefined, {r0} %0: undefined|object
// CHECK-NEXT:                 LIRReifyArgumentsLooseInst {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %4 = LoadStackInst (:undefined|object) {r0} %0: undefined|object
// CHECK-NEXT:  {r0}      %5 = UnionNarrowTrustedInst (:object) {r0} %4: undefined|object
// CHECK-NEXT:  {r0}      %6 = BinaryAddInst (:string|number|bigint) {r0} %5: object, {r0} %5: object
// CHECK-NEXT:                 ReturnInst {r0} %6: string|number|bigint
// CHECK-NEXT:function_end

// CHECK:function check_phi_handling(x: any): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 StoreStackInst {np0} %1: undefined, {r0} %0: undefined|object
// CHECK-NEXT:  {r1}      %3 = LoadParamInst (:any) %x: any
// CHECK-NEXT:                 CondBranchInst {r1} %3: any, %BB1, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r0}      %5 = AllocArrayInst (:object) 1: number, 1: number
// CHECK-NEXT:  {r0}      %6 = MovInst (:object) {r0} %5: object
// CHECK-NEXT:                 BranchInst %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r0}      %8 = PhiInst (:object) {r0} %6: object, %BB1, {r0} %13: object, %BB3
// CHECK-NEXT:                 ReturnInst {r0} %8: object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:                 LIRReifyArgumentsLooseInst {r0} %0: undefined|object
// CHECK-NEXT:  {r0}     %11 = LoadStackInst (:undefined|object) {r0} %0: undefined|object
// CHECK-NEXT:  {r0}     %12 = UnionNarrowTrustedInst (:object) {r0} %11: undefined|object
// CHECK-NEXT:  {r0}     %13 = MovInst (:object) {r0} %12: object
// CHECK-NEXT:                 BranchInst %BB2
// CHECK-NEXT:function_end
