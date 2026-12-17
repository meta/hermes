/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -dump-ra %s | %FileCheckOrRegen --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines --check-prefix=EXEC %s
// Ensure that the register allocator correctly handles cycles between Phi-nodes.

function foo (a, b) {
    var t;
    for(;;) {
        t = a;
        a = b;
        b = t;
    }
}

// Same cycle, executed: the second protective copy of the swap gets the
// register of its source, so the swap relies on the first copy.
function swapPrint(a, b, n) {
  var t;
  for (var i = 0; i < n; ++i) {
    t = a;
    a = b;
    b = t;
    print(a + ',' + b);
  }
}

swapPrint('A', 'B', 2);
// EXEC: B,A
// EXEC-NEXT: A,B

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "foo": string
// CHECK-NEXT:                 DeclareGlobalVarInst "swapPrint": string
// CHECK-NEXT:  {r0}      %2 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r1}      %4 = CreateFunctionInst (:untypedFunction) {np0} %3: undefined, empty: any, %foo(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r1} %4: untypedFunction, {r0} %2: object, "foo": string
// CHECK-NEXT:  {r1}      %6 = CreateFunctionInst (:untypedFunction) {np0} %3: undefined, empty: any, %swapPrint(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r1} %6: untypedFunction, {r0} %2: object, "swapPrint": string
// CHECK-NEXT:  {r2}      %8 = LoadPropertyInst (:any) {r0} %2: object, "swapPrint": string
// CHECK-NEXT:  {n0}      %9 = LIRLoadConstInst (:number) 2: number
// CHECK-NEXT:  {r1}     %10 = LIRLoadConstInst (:string) "B": string
// CHECK-NEXT:  {r0}     %11 = LIRLoadConstInst (:string) "A": string
// CHECK-NEXT:  {r0}     %12 = HBCCallNInst (:any) {r2} %8: any, empty: any, false: boolean, empty: any, undefined: undefined, {np0} %3: undefined, {r0} %11: string, {r1} %10: string, {n0} %9: number
// CHECK-NEXT:                 ReturnInst {r0} %12: any
// CHECK-NEXT:function_end

// CHECK:function foo(a: any, b: any): any [noReturn]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r1}      %0 = LoadParamInst (:any) %a: any
// CHECK-NEXT:  {r0}      %1 = LoadParamInst (:any) %b: any
// CHECK-NEXT:  {r0}      %2 = MovInst (:any) {r0} %1: any
// CHECK-NEXT:  {r1}      %3 = MovInst (:any) {r1} %0: any
// CHECK-NEXT:                 BranchInst %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r0}      %5 = PhiInst (:any) {r0} %2: any, %BB0, {r0} %9: any, %BB1
// CHECK-NEXT:  {r1}      %6 = PhiInst (:any) {r1} %3: any, %BB0, {r1} %10: any, %BB1
// CHECK-NEXT:  {r2}      %7 = MovInst (:any) {r0} %5: any
// CHECK-NEXT:  {r1}      %8 = MovInst (:any) {r1} %6: any
// CHECK-NEXT:  {r0}      %9 = MovInst (:any) {r1} %8: any
// CHECK-NEXT:  {r1}     %10 = MovInst (:any) {r2} %7: any
// CHECK-NEXT:                 BranchInst %BB1
// CHECK-NEXT:function_end

// CHECK:function swapPrint(a: any, b: any, n: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r4}      %0 = LoadParamInst (:any) %a: any
// CHECK-NEXT:  {r3}      %1 = LoadParamInst (:any) %b: any
// CHECK-NEXT:  {r2}      %2 = LoadParamInst (:any) %n: any
// CHECK-NEXT:  {n1}      %3 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:  {np1}     %4 = BinaryLessThanInst (:boolean) {n1} %3: number, {r2} %2: any
// CHECK-NEXT:  {r1}      %5 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r0}      %6 = LIRLoadConstInst (:string) ",": string
// CHECK-NEXT:  {np0}     %7 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {n0}      %8 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  {n1}      %9 = MovInst (:number) {n1} %3: number
// CHECK-NEXT:  {r3}     %10 = MovInst (:any) {r3} %1: any
// CHECK-NEXT:  {r4}     %11 = MovInst (:any) {r4} %0: any
// CHECK-NEXT:                 CondBranchInst {np1} %4: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n1}     %13 = PhiInst (:number) {n1} %9: number, %BB0, {n1} %25: number, %BB1
// CHECK-NEXT:  {r3}     %14 = PhiInst (:any) {r3} %10: any, %BB0, {r3} %23: any, %BB1
// CHECK-NEXT:  {r4}     %15 = PhiInst (:any) {r4} %11: any, %BB0, {r4} %24: any, %BB1
// CHECK-NEXT:  {r6}     %16 = TryLoadGlobalPropertyInst (:any) {r1} %5: object, "print": string
// CHECK-NEXT:  {r5}     %17 = BinaryAddInst (:string) {r3} %14: any, {r0} %6: string
// CHECK-NEXT:  {r5}     %18 = BinaryAddInst (:string) {r5} %17: string, {r4} %15: any
// CHECK-NEXT:  {r5}     %19 = HBCCallNInst (:any) {r6} %16: any, empty: any, false: boolean, empty: any, undefined: undefined, {np0} %7: undefined, {r5} %18: string
// CHECK-NEXT:  {n1}     %20 = FAddInst (:number) {n1} %13: number, {n0} %8: number
// CHECK-NEXT:  {r5}     %21 = MovInst (:any) {r3} %14: any
// CHECK-NEXT:  {r4}     %22 = MovInst (:any) {r4} %15: any
// CHECK-NEXT:  {r3}     %23 = MovInst (:any) {r4} %22: any
// CHECK-NEXT:  {r4}     %24 = MovInst (:any) {r5} %21: any
// CHECK-NEXT:  {n1}     %25 = MovInst (:number) {n1} %20: number
// CHECK-NEXT:                 CmpBrLessThanInst {n1} %25: number, {r2} %2: any, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:                 ReturnInst {np0} %7: undefined
// CHECK-NEXT:function_end
