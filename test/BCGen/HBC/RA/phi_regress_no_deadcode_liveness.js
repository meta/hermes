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
// CHKRA-NEXT:  {r3}      %0 = AllocStackInst (:undefined|object) $arguments: any
// CHKRA-NEXT:  {r0}      %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKRA-NEXT:                 StoreStackInst {r0} %1: undefined, {r3} %0: undefined|object
// CHKRA-NEXT:  {r1}      %3 = LoadParamInst (:any) %d: any
// CHKRA-NEXT:                 CmpBrStrictlyNotEqualInst {r1} %3: any, {r0} %1: undefined, %BB2, %BB1
// CHKRA-NEXT:%BB1:
// CHKRA-NEXT:  {r2}      %5 = AllocStackInst (:any) $?anon_0_iter: any
// CHKRA-NEXT:  {r1}      %6 = AllocStackInst (:any) $?anon_1_sourceOrNext: any
// CHKRA-NEXT:                 LIRReifyArgumentsLooseInst {r3} %0: undefined|object
// CHKRA-NEXT:  {r3}      %8 = LoadStackInst (:undefined|object) {r3} %0: undefined|object
// CHKRA-NEXT:  {r3}      %9 = UnionNarrowTrustedInst (:object) {r3} %8: undefined|object
// CHKRA-NEXT:                 StoreStackInst {r3} %9: object, {r1} %6: any
// CHKRA-NEXT:  {r3}     %11 = IteratorBeginInst (:any) {r1} %6: any
// CHKRA-NEXT:                 StoreStackInst {r3} %11: any, {r2} %5: any
// CHKRA-NEXT:                 TryStartInst %BB4, %BB6
// CHKRA-NEXT:%BB2:
// CHKRA-NEXT:                 ReturnInst {r0} %1: undefined
// CHKRA-NEXT:%BB3:
// CHKRA-NEXT:  {r1}     %15 = PhiInst (:any) {r1} %20: any, %BB4, {r1} %27: any, %BB7
// CHKRA-NEXT:  {r2}     %16 = LoadStackInst (:any) {r2} %5: any
// CHKRA-NEXT:  {r2}     %17 = IteratorCloseInst (:any) {r2} %16: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %15: any
// CHKRA-NEXT:%BB4:
// CHKRA-NEXT:  {r1}     %19 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %20 = MovInst (:any) {r1} %19: any
// CHKRA-NEXT:                 BranchInst %BB3
// CHKRA-NEXT:%BB5:
// CHKRA-NEXT:  {r1}     %22 = LoadStackInst (:any) {r1} %6: any
// CHKRA-NEXT:  {r4}     %23 = IteratorNextInst (:any) {r2} %5: any, {r1} %22: any
// CHKRA-NEXT:                 TryStartInst %BB7, %BB9
// CHKRA-NEXT:%BB6:
// CHKRA-NEXT:                 TryEndInst %BB4, %BB5
// CHKRA-NEXT:%BB7:
// CHKRA-NEXT:  {r1}     %26 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %27 = MovInst (:any) {r1} %26: any
// CHKRA-NEXT:                 BranchInst %BB3
// CHKRA-NEXT:%BB8:
// CHKRA-NEXT:  {r1}     %29 = LoadStackInst (:any) {r2} %5: any
// CHKRA-NEXT:  {r1}     %30 = IteratorCloseInst (:any) {r1} %29: any, false: boolean
// CHKRA-NEXT:                 BranchInst %BB2
// CHKRA-NEXT:%BB9:
// CHKRA-NEXT:  {r3}     %32 = AllocStackInst (:any) $?anon_4_iter: any
// CHKRA-NEXT:  {r1}     %33 = AllocStackInst (:any) $?anon_5_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r4} %23: any, {r1} %33: any
// CHKRA-NEXT:  {r4}     %35 = IteratorBeginInst (:any) {r1} %33: any
// CHKRA-NEXT:                 StoreStackInst {r4} %35: any, {r3} %32: any
// CHKRA-NEXT:                 TryStartInst %BB11, %BB13
// CHKRA-NEXT:%BB10:
// CHKRA-NEXT:  {r1}     %38 = PhiInst (:any) {r1} %43: any, %BB11, {r1} %50: any, %BB14
// CHKRA-NEXT:  {r3}     %39 = LoadStackInst (:any) {r3} %32: any
// CHKRA-NEXT:  {r3}     %40 = IteratorCloseInst (:any) {r3} %39: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %38: any, %BB7
// CHKRA-NEXT:%BB11:
// CHKRA-NEXT:  {r1}     %42 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %43 = MovInst (:any) {r1} %42: any
// CHKRA-NEXT:                 BranchInst %BB10
// CHKRA-NEXT:%BB12:
// CHKRA-NEXT:  {r1}     %45 = LoadStackInst (:any) {r1} %33: any
// CHKRA-NEXT:  {r5}     %46 = IteratorNextInst (:any) {r3} %32: any, {r1} %45: any
// CHKRA-NEXT:                 TryStartInst %BB14, %BB16
// CHKRA-NEXT:%BB13:
// CHKRA-NEXT:                 TryEndInst %BB11, %BB12
// CHKRA-NEXT:%BB14:
// CHKRA-NEXT:  {r1}     %49 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %50 = MovInst (:any) {r1} %49: any
// CHKRA-NEXT:                 BranchInst %BB10
// CHKRA-NEXT:%BB15:
// CHKRA-NEXT:  {r1}     %52 = LoadStackInst (:any) {r3} %32: any
// CHKRA-NEXT:  {r1}     %53 = IteratorCloseInst (:any) {r1} %52: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB7, %BB8
// CHKRA-NEXT:%BB16:
// CHKRA-NEXT:  {r4}     %55 = AllocStackInst (:any) $?anon_8_iter: any
// CHKRA-NEXT:  {r1}     %56 = AllocStackInst (:any) $?anon_9_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r5} %46: any, {r1} %56: any
// CHKRA-NEXT:  {r5}     %58 = IteratorBeginInst (:any) {r1} %56: any
// CHKRA-NEXT:                 StoreStackInst {r5} %58: any, {r4} %55: any
// CHKRA-NEXT:                 TryStartInst %BB18, %BB20
// CHKRA-NEXT:%BB17:
// CHKRA-NEXT:  {r1}     %61 = PhiInst (:any) {r1} %66: any, %BB18, {r1} %73: any, %BB21
// CHKRA-NEXT:  {r4}     %62 = LoadStackInst (:any) {r4} %55: any
// CHKRA-NEXT:  {r4}     %63 = IteratorCloseInst (:any) {r4} %62: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %61: any, %BB14
// CHKRA-NEXT:%BB18:
// CHKRA-NEXT:  {r1}     %65 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %66 = MovInst (:any) {r1} %65: any
// CHKRA-NEXT:                 BranchInst %BB17
// CHKRA-NEXT:%BB19:
// CHKRA-NEXT:  {r1}     %68 = LoadStackInst (:any) {r1} %56: any
// CHKRA-NEXT:  {r6}     %69 = IteratorNextInst (:any) {r4} %55: any, {r1} %68: any
// CHKRA-NEXT:                 TryStartInst %BB21, %BB23
// CHKRA-NEXT:%BB20:
// CHKRA-NEXT:                 TryEndInst %BB18, %BB19
// CHKRA-NEXT:%BB21:
// CHKRA-NEXT:  {r1}     %72 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %73 = MovInst (:any) {r1} %72: any
// CHKRA-NEXT:                 BranchInst %BB17
// CHKRA-NEXT:%BB22:
// CHKRA-NEXT:  {r1}     %75 = LoadStackInst (:any) {r4} %55: any
// CHKRA-NEXT:  {r1}     %76 = IteratorCloseInst (:any) {r1} %75: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB14, %BB15
// CHKRA-NEXT:%BB23:
// CHKRA-NEXT:  {r5}     %78 = AllocStackInst (:any) $?anon_12_iter: any
// CHKRA-NEXT:  {r1}     %79 = AllocStackInst (:any) $?anon_13_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r6} %69: any, {r1} %79: any
// CHKRA-NEXT:  {r6}     %81 = IteratorBeginInst (:any) {r1} %79: any
// CHKRA-NEXT:                 StoreStackInst {r6} %81: any, {r5} %78: any
// CHKRA-NEXT:                 TryStartInst %BB25, %BB27
// CHKRA-NEXT:%BB24:
// CHKRA-NEXT:  {r1}     %84 = PhiInst (:any) {r1} %89: any, %BB25, {r1} %96: any, %BB28
// CHKRA-NEXT:  {r5}     %85 = LoadStackInst (:any) {r5} %78: any
// CHKRA-NEXT:  {r5}     %86 = IteratorCloseInst (:any) {r5} %85: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %84: any, %BB21
// CHKRA-NEXT:%BB25:
// CHKRA-NEXT:  {r1}     %88 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %89 = MovInst (:any) {r1} %88: any
// CHKRA-NEXT:                 BranchInst %BB24
// CHKRA-NEXT:%BB26:
// CHKRA-NEXT:  {r1}     %91 = LoadStackInst (:any) {r1} %79: any
// CHKRA-NEXT:  {r1}     %92 = IteratorNextInst (:any) {r5} %78: any, {r1} %91: any
// CHKRA-NEXT:                 TryStartInst %BB28, %BB30
// CHKRA-NEXT:%BB27:
// CHKRA-NEXT:                 TryEndInst %BB25, %BB26
// CHKRA-NEXT:%BB28:
// CHKRA-NEXT:  {r1}     %95 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %96 = MovInst (:any) {r1} %95: any
// CHKRA-NEXT:                 BranchInst %BB24
// CHKRA-NEXT:%BB29:
// CHKRA-NEXT:  {r1}     %98 = LoadStackInst (:any) {r5} %78: any
// CHKRA-NEXT:  {r1}     %99 = IteratorCloseInst (:any) {r1} %98: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB21, %BB22
// CHKRA-NEXT:%BB30:
// CHKRA-NEXT:  {r7}     %101 = LoadPropertyInst (:any) {r1} %92: any, "z": string
// CHKRA-NEXT:  {r6}     %102 = AllocStackInst (:any) $?anon_16_iter: any
// CHKRA-NEXT:  {r1}     %103 = AllocStackInst (:any) $?anon_17_sourceOrNext: any
// CHKRA-NEXT:                 StoreStackInst {r7} %101: any, {r1} %103: any
// CHKRA-NEXT:  {r7}     %105 = IteratorBeginInst (:any) {r1} %103: any
// CHKRA-NEXT:                 StoreStackInst {r7} %105: any, {r6} %102: any
// CHKRA-NEXT:                 TryStartInst %BB32, %BB34
// CHKRA-NEXT:%BB31:
// CHKRA-NEXT:  {r1}     %108 = PhiInst (:any) {r1} %113: any, %BB32, {r1} %120: any, %BB35
// CHKRA-NEXT:  {r6}     %109 = LoadStackInst (:any) {r6} %102: any
// CHKRA-NEXT:  {r6}     %110 = IteratorCloseInst (:any) {r6} %109: any, true: boolean
// CHKRA-NEXT:                 ThrowInst {r1} %108: any, %BB28
// CHKRA-NEXT:%BB32:
// CHKRA-NEXT:  {r1}     %112 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %113 = MovInst (:any) {r1} %112: any
// CHKRA-NEXT:                 BranchInst %BB31
// CHKRA-NEXT:%BB33:
// CHKRA-NEXT:  {r1}     %115 = LoadStackInst (:any) {r1} %103: any
// CHKRA-NEXT:  {r1}     %116 = IteratorNextInst (:any) {r6} %102: any, {r1} %115: any
// CHKRA-NEXT:                 TryStartInst %BB35, %BB37
// CHKRA-NEXT:%BB34:
// CHKRA-NEXT:                 TryEndInst %BB32, %BB33
// CHKRA-NEXT:%BB35:
// CHKRA-NEXT:  {r1}     %119 = CatchInst (:any)
// CHKRA-NEXT:  {r1}     %120 = MovInst (:any) {r1} %119: any
// CHKRA-NEXT:                 BranchInst %BB31
// CHKRA-NEXT:%BB36:
// CHKRA-NEXT:  {r1}     %122 = LoadStackInst (:any) {r6} %102: any
// CHKRA-NEXT:  {r1}     %123 = IteratorCloseInst (:any) {r1} %122: any, false: boolean
// CHKRA-NEXT:                 TryEndInst %BB28, %BB29
// CHKRA-NEXT:%BB37:
// CHKRA-NEXT:                 HBCCmpBrTypeOfIsInst {r1} %116: any, typeOfIs(Undefined,Null), %BB38, %BB39
// CHKRA-NEXT:%BB38:
// CHKRA-NEXT:  {r1}     %126 = LIRLoadConstInst (:string) "Cannot destructure 'undefined' or 'null'.": string
// CHKRA-NEXT:  {r1}     %127 = CallBuiltinInst (:any) [HermesBuiltin.throwTypeError]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, {r1} %126: string
// CHKRA-NEXT:                 UnreachableInst
// CHKRA-NEXT:%BB39:
// CHKRA-NEXT:                 TryEndInst %BB35, %BB36
// CHKRA-NEXT:function_end
