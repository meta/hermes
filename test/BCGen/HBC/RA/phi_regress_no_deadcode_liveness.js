/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O --target=HBC -dump-ra %s | %FileCheckOrRegen %s --check-prefix=CHKRA --match-full-lines
// Ensure that phi node does not update deadcode liveness interval
function b(d=([[[[{z:[{}]}]]]]=arguments)) {}

// Auto-generated content below. Please do not modify manually.

// CHKRA:function global(): undefined
// CHKRA-NEXT:%BB0:
// CHKRA-NEXT:                 DeclareGlobalVarInst "b": string
// CHKRA-NEXT:  {r1}      %1 = LIRGetGlobalObjectInst (:object)
// CHKRA-NEXT:  {np0}     %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKRA-NEXT:  {r0}      %3 = CreateFunctionInst (:untypedFunction) {np0} %2: undefined, empty: any, %b(): functionCode(untyped)
// CHKRA-NEXT:                 StorePropertyLooseInst {r0} %3: untypedFunction, {r1} %1: object, "b": string
// CHKRA-NEXT:                 ReturnInst {np0} %2: undefined
// CHKRA-NEXT:function_end

// CHKRA:function b(d: any): undefined
// CHKRA-NEXT:%BB0:
// CHKRA-NEXT:  {r1}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHKRA-NEXT:  {r0}      %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKRA-NEXT:                 StoreStackInst {r0} %1: undefined, {r1} %0: undefined|object
// CHKRA-NEXT:  {r2}      %3 = LoadParamInst (:any) %d: any
// CHKRA-NEXT:                 CmpBrStrictlyNotEqualInst {r2} %3: any, {r0} %1: undefined, %BB2, %BB1
// CHKRA-NEXT:%BB1:
// CHKRA-NEXT:  {r3}      %5 = AllocStackInst (:any) $?anon_0_iter: any
// CHKRA-NEXT:  {r2}      %6 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHKRA-NEXT:                 LIRReifyArgumentsLooseInst {r1} %0: undefined|object
// CHKRA-NEXT:  {r1}      %8 = LoadStackInst (:undefined|object) {r1} %0: undefined|object
// CHKRA-NEXT:  {r1}      %9 = UnionNarrowTrustedInst (:object) {r1} %8: undefined|object
// CHKRA-NEXT:                 StoreStackInst {r1} %9: object, {r2} %6: any
// CHKRA-NEXT:  {r1}     %11 = IteratorBeginInst (:any) {r2} %6: any
// CHKRA-NEXT:                 StoreStackInst {r1} %11: any, {r3} %5: any
// CHKRA-NEXT:                 TryStartInst %BB4, %BB6
// CHKRA-NEXT:%BB2:
// CHKRA-NEXT:                 ReturnInst {r0} %1: undefined
// CHKRA-NEXT:%BB3:
// CHKRA-NEXT:  {r1}     %15 = PhiInst (:any) {r1} %21: any, %BB4, {r1} %28: any, %BB7
// CHKRA-NEXT:  {r3}     %16 = LoadStackInst (:any) {r3} %5: any
// CHKRA-NEXT:  {r2}     %17 = LoadStackInst (:any) {r2} %6: any
// CHKRA-NEXT:  {r2}     %18 = IteratorCloseInst (:any) {r3} %16: any, {r2} %17: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %15: any
// CHKRA-NEXT:%BB4:
// CHKRA-NEXT:  {r1}     %20 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %21 = MovInst (:any) {r1} %20: any
// CHKRA-NEXT:                 BranchInst %BB3
// CHKRA-NEXT:%BB5:
// CHKRA-NEXT:  {r1}     %23 = LoadStackInst (:any) {r2} %6: any
// CHKRA-NEXT:  {r1}     %24 = IteratorNextInst (:any) {r3} %5: any, {r1} %23: any
// CHKRA-NEXT:                 TryStartInst %BB7, %BB9
// CHKRA-NEXT:%BB6:
// CHKRA-NEXT:                 TryEndInst %BB4, %BB5
// CHKRA-NEXT:%BB7:
// CHKRA-NEXT:  {r1}     %27 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %28 = MovInst (:any) {r1} %27: any
// CHKRA-NEXT:                 BranchInst %BB3
// CHKRA-NEXT:%BB8:
// CHKRA-NEXT:  {r12}    %30 = LoadStackInst (:any) {r3} %5: any
// CHKRA-NEXT:  {r1}     %31 = LoadStackInst (:any) {r2} %6: any
// CHKRA-NEXT:  {r1}     %32 = IteratorCloseInst (:any) {r12} %30: any, {r1} %31: any, false: boolean
// CHKRA-NEXT:                 BranchInst %BB2
// CHKRA-NEXT:%BB9:
// CHKRA-NEXT:  {r5}     %34 = AllocStackInst (:any) $?anon_4_iter: any
// CHKRA-NEXT:  {r4}     %35 = AllocStackInst (:any) $?anon_5_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r1} %24: any, {r4} %35: any
// CHKRA-NEXT:  {r1}     %37 = IteratorBeginInst (:any) {r4} %35: any
// CHKRA-NEXT:                 StoreStackInst {r1} %37: any, {r5} %34: any
// CHKRA-NEXT:                 TryStartInst %BB11, %BB13
// CHKRA-NEXT:%BB10:
// CHKRA-NEXT:  {r1}     %40 = PhiInst (:any) {r1} %46: any, %BB11, {r1} %53: any, %BB14
// CHKRA-NEXT:  {r5}     %41 = LoadStackInst (:any) {r5} %34: any
// CHKRA-NEXT:  {r4}     %42 = LoadStackInst (:any) {r4} %35: any
// CHKRA-NEXT:  {r4}     %43 = IteratorCloseInst (:any) {r5} %41: any, {r4} %42: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %40: any, %BB7
// CHKRA-NEXT:%BB11:
// CHKRA-NEXT:  {r1}     %45 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %46 = MovInst (:any) {r1} %45: any
// CHKRA-NEXT:                 BranchInst %BB10
// CHKRA-NEXT:%BB12:
// CHKRA-NEXT:  {r1}     %48 = LoadStackInst (:any) {r4} %35: any
// CHKRA-NEXT:  {r1}     %49 = IteratorNextInst (:any) {r5} %34: any, {r1} %48: any
// CHKRA-NEXT:                 TryStartInst %BB14, %BB16
// CHKRA-NEXT:%BB13:
// CHKRA-NEXT:                 TryEndInst %BB11, %BB12
// CHKRA-NEXT:%BB14:
// CHKRA-NEXT:  {r1}     %52 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %53 = MovInst (:any) {r1} %52: any
// CHKRA-NEXT:                 BranchInst %BB10
// CHKRA-NEXT:%BB15:
// CHKRA-NEXT:  {r12}    %55 = LoadStackInst (:any) {r5} %34: any
// CHKRA-NEXT:  {r1}     %56 = LoadStackInst (:any) {r4} %35: any
// CHKRA-NEXT:  {r1}     %57 = IteratorCloseInst (:any) {r12} %55: any, {r1} %56: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB7, %BB8
// CHKRA-NEXT:%BB16:
// CHKRA-NEXT:  {r7}     %59 = AllocStackInst (:any) $?anon_8_iter: any
// CHKRA-NEXT:  {r6}     %60 = AllocStackInst (:any) $?anon_9_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r1} %49: any, {r6} %60: any
// CHKRA-NEXT:  {r1}     %62 = IteratorBeginInst (:any) {r6} %60: any
// CHKRA-NEXT:                 StoreStackInst {r1} %62: any, {r7} %59: any
// CHKRA-NEXT:                 TryStartInst %BB18, %BB20
// CHKRA-NEXT:%BB17:
// CHKRA-NEXT:  {r1}     %65 = PhiInst (:any) {r1} %71: any, %BB18, {r1} %78: any, %BB21
// CHKRA-NEXT:  {r7}     %66 = LoadStackInst (:any) {r7} %59: any
// CHKRA-NEXT:  {r6}     %67 = LoadStackInst (:any) {r6} %60: any
// CHKRA-NEXT:  {r6}     %68 = IteratorCloseInst (:any) {r7} %66: any, {r6} %67: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %65: any, %BB14
// CHKRA-NEXT:%BB18:
// CHKRA-NEXT:  {r1}     %70 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %71 = MovInst (:any) {r1} %70: any
// CHKRA-NEXT:                 BranchInst %BB17
// CHKRA-NEXT:%BB19:
// CHKRA-NEXT:  {r1}     %73 = LoadStackInst (:any) {r6} %60: any
// CHKRA-NEXT:  {r1}     %74 = IteratorNextInst (:any) {r7} %59: any, {r1} %73: any
// CHKRA-NEXT:                 TryStartInst %BB21, %BB23
// CHKRA-NEXT:%BB20:
// CHKRA-NEXT:                 TryEndInst %BB18, %BB19
// CHKRA-NEXT:%BB21:
// CHKRA-NEXT:  {r1}     %77 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %78 = MovInst (:any) {r1} %77: any
// CHKRA-NEXT:                 BranchInst %BB17
// CHKRA-NEXT:%BB22:
// CHKRA-NEXT:  {r12}    %80 = LoadStackInst (:any) {r7} %59: any
// CHKRA-NEXT:  {r1}     %81 = LoadStackInst (:any) {r6} %60: any
// CHKRA-NEXT:  {r1}     %82 = IteratorCloseInst (:any) {r12} %80: any, {r1} %81: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB14, %BB15
// CHKRA-NEXT:%BB23:
// CHKRA-NEXT:  {r9}     %84 = AllocStackInst (:any) $?anon_12_iter: any
// CHKRA-NEXT:  {r8}     %85 = AllocStackInst (:any) $?anon_13_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r1} %74: any, {r8} %85: any
// CHKRA-NEXT:  {r1}     %87 = IteratorBeginInst (:any) {r8} %85: any
// CHKRA-NEXT:                 StoreStackInst {r1} %87: any, {r9} %84: any
// CHKRA-NEXT:                 TryStartInst %BB25, %BB27
// CHKRA-NEXT:%BB24:
// CHKRA-NEXT:  {r1}     %90 = PhiInst (:any) {r1} %96: any, %BB25, {r1} %103: any, %BB28
// CHKRA-NEXT:  {r9}     %91 = LoadStackInst (:any) {r9} %84: any
// CHKRA-NEXT:  {r8}     %92 = LoadStackInst (:any) {r8} %85: any
// CHKRA-NEXT:  {r8}     %93 = IteratorCloseInst (:any) {r9} %91: any, {r8} %92: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %90: any, %BB21
// CHKRA-NEXT:%BB25:
// CHKRA-NEXT:  {r1}     %95 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %96 = MovInst (:any) {r1} %95: any
// CHKRA-NEXT:                 BranchInst %BB24
// CHKRA-NEXT:%BB26:
// CHKRA-NEXT:  {r1}     %98 = LoadStackInst (:any) {r8} %85: any
// CHKRA-NEXT:  {r1}     %99 = IteratorNextInst (:any) {r9} %84: any, {r1} %98: any
// CHKRA-NEXT:                 TryStartInst %BB28, %BB30
// CHKRA-NEXT:%BB27:
// CHKRA-NEXT:                 TryEndInst %BB25, %BB26
// CHKRA-NEXT:%BB28:
// CHKRA-NEXT:  {r1}     %102 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %103 = MovInst (:any) {r1} %102: any
// CHKRA-NEXT:                 BranchInst %BB24
// CHKRA-NEXT:%BB29:
// CHKRA-NEXT:  {r12}    %105 = LoadStackInst (:any) {r9} %84: any
// CHKRA-NEXT:  {r1}     %106 = LoadStackInst (:any) {r8} %85: any
// CHKRA-NEXT:  {r1}     %107 = IteratorCloseInst (:any) {r12} %105: any, {r1} %106: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB21, %BB22
// CHKRA-NEXT:%BB30:
// CHKRA-NEXT:  {r1}     %109 = LoadPropertyInst (:any) {r1} %99: any, "z": string
// CHKRA-NEXT:  {r11}    %110 = AllocStackInst (:any) $?anon_16_iter: any
// CHKRA-NEXT:  {r10}    %111 = AllocStackInst (:any) $?anon_17_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r1} %109: any, {r10} %111: any
// CHKRA-NEXT:  {r1}     %113 = IteratorBeginInst (:any) {r10} %111: any
// CHKRA-NEXT:                 StoreStackInst {r1} %113: any, {r11} %110: any
// CHKRA-NEXT:                 TryStartInst %BB32, %BB34
// CHKRA-NEXT:%BB31:
// CHKRA-NEXT:  {r1}     %116 = PhiInst (:any) {r1} %122: any, %BB32, {r1} %129: any, %BB35
// CHKRA-NEXT:  {r11}    %117 = LoadStackInst (:any) {r11} %110: any
// CHKRA-NEXT:  {r10}    %118 = LoadStackInst (:any) {r10} %111: any
// CHKRA-NEXT:  {r10}    %119 = IteratorCloseInst (:any) {r11} %117: any, {r10} %118: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %116: any, %BB28
// CHKRA-NEXT:%BB32:
// CHKRA-NEXT:  {r1}     %121 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %122 = MovInst (:any) {r1} %121: any
// CHKRA-NEXT:                 BranchInst %BB31
// CHKRA-NEXT:%BB33:
// CHKRA-NEXT:  {r1}     %124 = LoadStackInst (:any) {r10} %111: any
// CHKRA-NEXT:  {r1}     %125 = IteratorNextInst (:any) {r11} %110: any, {r1} %124: any
// CHKRA-NEXT:                 TryStartInst %BB35, %BB37
// CHKRA-NEXT:%BB34:
// CHKRA-NEXT:                 TryEndInst %BB32, %BB33
// CHKRA-NEXT:%BB35:
// CHKRA-NEXT:  {r1}     %128 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %129 = MovInst (:any) {r1} %128: any
// CHKRA-NEXT:                 BranchInst %BB31
// CHKRA-NEXT:%BB36:
// CHKRA-NEXT:  {r12}    %131 = LoadStackInst (:any) {r11} %110: any
// CHKRA-NEXT:  {r1}     %132 = LoadStackInst (:any) {r10} %111: any
// CHKRA-NEXT:  {r1}     %133 = IteratorCloseInst (:any) {r12} %131: any, {r1} %132: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB28, %BB29
// CHKRA-NEXT:%BB37:
// CHKRA-NEXT:                 HBCCmpBrTypeOfIsInst {r1} %125: any, typeOfIs(Undefined,Null), %BB38, %BB39
// CHKRA-NEXT:%BB38:
// CHKRA-NEXT:  {r1}     %136 = LIRLoadConstInst (:string) "Cannot destructure 'undefined' or 'null'.": string
// CHKRA-NEXT:  {r1}     %137 = CallBuiltinInst (:any) [HermesBuiltin.throwTypeError]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, {r1} %136: string
// CHKRA-NEXT:                 UnreachableInst
// CHKRA-NEXT:%BB39:
// CHKRA-NEXT:                 TryEndInst %BB35, %BB36
// CHKRA-NEXT:function_end
