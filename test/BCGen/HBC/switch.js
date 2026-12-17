/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -target=HBC -dump-ra -O %s | %FileCheckOrRegen --match-full-lines %s

function f(x) {
  var str = "";
  switch (x) {
    case 0:
      return "regular";
    case 1:
    case 2:
      return "multicase";
    case 3:
      str +="fall";
    case 4:
      str +="through";
      return str;
    default:
      return "default";
  }
}

function regress1(w) {
  // This structure caused an IR verification failure.
  var v=0;
  while(true) {
    print(v);
    switch (w) {
      case 1:
        v=1;
      case 0:
        v=2;
    }
  }
}

function jump_table(x) {
    switch (x) {
        case 0:
	        return "foo"
        case 1:
	        return "bar"
        case 2:
	        return "baz"
        case 3:
            return "foo1"
        case 4:
            return "bar2"
        case 5:
            return "baz3"
        case 6:
            return "foo4"
        case 8:
            return "bar5"
        case 9:
            return "baz6"
        case 10:
            return "baz9"
    }
}

function string_switch(x) {
    switch (x) {
    case "a":
	return 1;
    case "b":
	return 2;
    case "c":
	return 3;
    }
}

function switch_uint32(x) {
  switch(x)
  {
    case 0x80000000:
    case 0x80000001:
    case 0x80000002:
    case 0x80000003:
    case 0x80000004:
    case 0x80000005:
    case 0x80000006:
    case 0x80000007:
    case 0x80000008:
    case 0x80000009:
      return 0;
  }
  return 1;
}

function switch_neg(x) {
  switch(x)
  {
    case -1:
    case -2:
    case -3:
    case -4:
    case -5:
    case -6:
    case -7:
    case -8:
    case -9:
      return 0;
  }
  return 1;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 DeclareGlobalVarInst "f": string
// CHECK-NEXT:                 DeclareGlobalVarInst "regress1": string
// CHECK-NEXT:                 DeclareGlobalVarInst "jump_table": string
// CHECK-NEXT:                 DeclareGlobalVarInst "string_switch": string
// CHECK-NEXT:                 DeclareGlobalVarInst "switch_uint32": string
// CHECK-NEXT:                 DeclareGlobalVarInst "switch_neg": string
// CHECK-NEXT:  {r1}      %6 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %7 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %8 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %f(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %8: untypedFunction, {r1} %6: object, "f": string
// CHECK-NEXT:  {r0}     %10 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %regress1(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %10: untypedFunction, {r1} %6: object, "regress1": string
// CHECK-NEXT:  {r0}     %12 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %jump_table(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %12: untypedFunction, {r1} %6: object, "jump_table": string
// CHECK-NEXT:  {r0}     %14 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %string_switch(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %14: untypedFunction, {r1} %6: object, "string_switch": string
// CHECK-NEXT:  {r0}     %16 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %switch_uint32(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %16: untypedFunction, {r1} %6: object, "switch_uint32": string
// CHECK-NEXT:  {r0}     %18 = CreateFunctionInst (:untypedFunction) {np0} %7: undefined, empty: any, %switch_neg(): functionCode(untyped)
// CHECK-NEXT:                 StorePropertyLooseInst {r0} %18: untypedFunction, {r1} %6: object, "switch_neg": string
// CHECK-NEXT:                 ReturnInst {np0} %7: undefined
// CHECK-NEXT:function_end

// CHECK:function f(x: any): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 BranchInst %BB10
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r0}      %1 = LIRLoadConstInst (:string) "regular": string
// CHECK-NEXT:                 ReturnInst {r0} %1: string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r0}      %3 = LIRLoadConstInst (:string) "multicase": string
// CHECK-NEXT:                 ReturnInst {r0} %3: string
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {r1}      %5 = LIRLoadConstInst (:string) "fall": string
// CHECK-NEXT:  {r1}      %6 = MovInst (:string) {r1} %5: string
// CHECK-NEXT:                 BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  {r1}      %8 = PhiInst (:string) {r1} %6: string, %BB3, {r1} %16: string, %BB6
// CHECK-NEXT:  {r0}      %9 = LIRLoadConstInst (:string) "through": string
// CHECK-NEXT:  {r0}     %10 = HBCStringConcatInst (:string) {r1} %8: string, {r0} %9: string
// CHECK-NEXT:                 ReturnInst {r0} %10: string
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {r0}     %12 = LIRLoadConstInst (:string) "default": string
// CHECK-NEXT:                 ReturnInst {r0} %12: string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  {r1}     %14 = LIRLoadConstInst (:string) "": string
// CHECK-NEXT:  {n0}     %15 = LIRLoadConstInst (:number) 4: number
// CHECK-NEXT:  {r1}     %16 = MovInst (:string) {r1} %14: string
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %15: number, {r0} %24: any, %BB4, %BB5
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  {n0}     %18 = LIRLoadConstInst (:number) 3: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %18: number, {r0} %24: any, %BB3, %BB6
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  {n0}     %20 = LIRLoadConstInst (:number) 2: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %20: number, {r0} %24: any, %BB2, %BB7
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  {n0}     %22 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %22: number, {r0} %24: any, %BB2, %BB8
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  {r0}     %24 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  {n0}     %25 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %25: number, {r0} %24: any, %BB1, %BB9
// CHECK-NEXT:function_end

// CHECK:function regress1(w: any): any [noReturn]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r1}      %0 = LoadParamInst (:any) %w: any
// CHECK-NEXT:  {n3}      %1 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:  {n2}      %2 = LIRLoadConstInst (:number) 2: number
// CHECK-NEXT:  {n1}      %3 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:  {r0}      %4 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {np0}     %5 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {n0}      %6 = MovInst (:number) {n3} %1: number
// CHECK-NEXT:                 BranchInst %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n0}      %8 = PhiInst (:number) {n0} %6: number, %BB0, {n0} %12: number, %BB2, {n0} %14: number, %BB3
// CHECK-NEXT:  {r2}      %9 = TryLoadGlobalPropertyInst (:any) {r0} %4: object, "print": string
// CHECK-NEXT:  {r2}     %10 = HBCCallNInst (:any) {r2} %9: any, empty: any, false: boolean, empty: any, undefined: undefined, {np0} %5: undefined, {n0} %8: number
// CHECK-NEXT:                 BranchInst %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {n0}     %12 = MovInst (:number) {n2} %2: number
// CHECK-NEXT:                 BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {n0}     %14 = MovInst (:number) {n0} %8: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n3} %1: number, {r1} %0: any, %BB2, %BB1
// CHECK-NEXT:%BB4:
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n1} %3: number, {r1} %0: any, %BB2, %BB3
// CHECK-NEXT:function_end

// CHECK:function jump_table(x: any): undefined|string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:                 UIntSwitchImmInst {r0} %0: any, %BB1, 11: number, 0: number, 0: number, %BB2, 1: number, %BB3, 2: number, %BB4, 3: number, %BB5, 4: number, %BB6, 5: number, %BB7, 6: number, %BB8, 8: number, %BB9, 9: number, %BB10, 10: number, %BB11
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {np0}     %2 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 ReturnInst {np0} %2: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r0}      %4 = LIRLoadConstInst (:string) "foo": string
// CHECK-NEXT:                 ReturnInst {r0} %4: string
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {r0}      %6 = LIRLoadConstInst (:string) "bar": string
// CHECK-NEXT:                 ReturnInst {r0} %6: string
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  {r0}      %8 = LIRLoadConstInst (:string) "baz": string
// CHECK-NEXT:                 ReturnInst {r0} %8: string
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {r0}     %10 = LIRLoadConstInst (:string) "foo1": string
// CHECK-NEXT:                 ReturnInst {r0} %10: string
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  {r0}     %12 = LIRLoadConstInst (:string) "bar2": string
// CHECK-NEXT:                 ReturnInst {r0} %12: string
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  {r0}     %14 = LIRLoadConstInst (:string) "baz3": string
// CHECK-NEXT:                 ReturnInst {r0} %14: string
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  {r0}     %16 = LIRLoadConstInst (:string) "foo4": string
// CHECK-NEXT:                 ReturnInst {r0} %16: string
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  {r0}     %18 = LIRLoadConstInst (:string) "bar5": string
// CHECK-NEXT:                 ReturnInst {r0} %18: string
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  {r0}     %20 = LIRLoadConstInst (:string) "baz6": string
// CHECK-NEXT:                 ReturnInst {r0} %20: string
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  {r0}     %22 = LIRLoadConstInst (:string) "baz9": string
// CHECK-NEXT:                 ReturnInst {r0} %22: string
// CHECK-NEXT:function_end

// CHECK:function string_switch(x: any): undefined|number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 BranchInst %BB7
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {np0}     %1 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:                 ReturnInst {np0} %1: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {n0}      %3 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:                 ReturnInst {n0} %3: number
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {n0}      %5 = LIRLoadConstInst (:number) 2: number
// CHECK-NEXT:                 ReturnInst {n0} %5: number
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  {n0}      %7 = LIRLoadConstInst (:number) 3: number
// CHECK-NEXT:                 ReturnInst {n0} %7: number
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {r0}      %9 = LIRLoadConstInst (:string) "c": string
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {r0} %9: string, {r1} %13: any, %BB4, %BB1
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  {r0}     %11 = LIRLoadConstInst (:string) "b": string
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {r0} %11: string, {r1} %13: any, %BB3, %BB5
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  {r1}     %13 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  {r0}     %14 = LIRLoadConstInst (:string) "a": string
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {r0} %14: string, {r1} %13: any, %BB2, %BB6
// CHECK-NEXT:function_end

// CHECK:function switch_uint32(x: any): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = LoadParamInst (:any) %x: any
// CHECK-NEXT:                 UIntSwitchImmInst {r0} %0: any, %BB1, 10: number, 2147483648: number, 2147483648: number, %BB2, 2147483649: number, %BB2, 2147483650: number, %BB2, 2147483651: number, %BB2, 2147483652: number, %BB2, 2147483653: number, %BB2, 2147483654: number, %BB2, 2147483655: number, %BB2, 2147483656: number, %BB2, 2147483657: number, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n0}      %2 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:                 ReturnInst {n0} %2: number
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {n0}      %4 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:                 ReturnInst {n0} %4: number
// CHECK-NEXT:function_end

// CHECK:function switch_neg(x: any): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:                 BranchInst %BB11
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {n0}      %1 = LIRLoadConstInst (:number) 1: number
// CHECK-NEXT:                 ReturnInst {n0} %1: number
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {n0}      %3 = LIRLoadConstInst (:number) 0: number
// CHECK-NEXT:                 ReturnInst {n0} %3: number
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {n0}      %5 = LIRLoadConstInst (:number) -9: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %5: number, {r0} %21: any, %BB2, %BB1
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  {n0}      %7 = LIRLoadConstInst (:number) -8: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %7: number, {r0} %21: any, %BB2, %BB3
// CHECK-NEXT:%BB5:
// CHECK-NEXT:  {n0}      %9 = LIRLoadConstInst (:number) -7: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %9: number, {r0} %21: any, %BB2, %BB4
// CHECK-NEXT:%BB6:
// CHECK-NEXT:  {n0}     %11 = LIRLoadConstInst (:number) -6: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %11: number, {r0} %21: any, %BB2, %BB5
// CHECK-NEXT:%BB7:
// CHECK-NEXT:  {n0}     %13 = LIRLoadConstInst (:number) -5: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %13: number, {r0} %21: any, %BB2, %BB6
// CHECK-NEXT:%BB8:
// CHECK-NEXT:  {n0}     %15 = LIRLoadConstInst (:number) -4: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %15: number, {r0} %21: any, %BB2, %BB7
// CHECK-NEXT:%BB9:
// CHECK-NEXT:  {n0}     %17 = LIRLoadConstInst (:number) -3: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %17: number, {r0} %21: any, %BB2, %BB8
// CHECK-NEXT:%BB10:
// CHECK-NEXT:  {n0}     %19 = LIRLoadConstInst (:number) -2: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %19: number, {r0} %21: any, %BB2, %BB9
// CHECK-NEXT:%BB11:
// CHECK-NEXT:  {r0}     %21 = LoadParamInst (:any) %x: any
// CHECK-NEXT:  {n0}     %22 = LIRLoadConstInst (:number) -1: number
// CHECK-NEXT:                 CmpBrStrictlyEqualInst {n0} %22: number, {r0} %21: any, %BB2, %BB10
// CHECK-NEXT:function_end
