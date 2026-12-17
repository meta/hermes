/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O %s -dump-ir | %FileCheckOrRegen --check-prefix=CHKIR %s

// Operations can no longer be assumed to return number -- they return a
// numeric when arguments types are unknown. This means that
//
//     number + ("thing" + "thing")
//
// can no longer be emitted with an AddN. This is also true for all other
// <foo>N operations.

function add() {
  return (1+(BigInt(2)+BigInt(0)));
}
function shl() {
  return (1+(BigInt(2)<<BigInt(1)));
}
function asr() {
  return (1+(BigInt(2)>>BigInt(1)));
}
function div() {
  return (1+(BigInt(2)/BigInt(1)));
}
function mul() {
  return (1+(BigInt(2)*BigInt(0)));
}
function rem() {
  return (1+(BigInt(2)%BigInt(1)));
}
function sub() {
  return (1+(a-BigInt(0)));
}
function and() {
  return (1+(BigInt(2)&BigInt(1)));
}
function or() {
  return (1+(BigInt(2)|BigInt(1)));
}
function xor() {
  return (1+(BigInt(2)^BigInt(1)));
}
function not() {
  return (1+(~a));
}
function neg() {
  return (1+(-a));
}

// Auto-generated content below. Please do not modify manually.

// CHKIR:function global(): undefined
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:       DeclareGlobalVarInst "add": string
// CHKIR-NEXT:       DeclareGlobalVarInst "shl": string
// CHKIR-NEXT:       DeclareGlobalVarInst "asr": string
// CHKIR-NEXT:       DeclareGlobalVarInst "div": string
// CHKIR-NEXT:       DeclareGlobalVarInst "mul": string
// CHKIR-NEXT:       DeclareGlobalVarInst "rem": string
// CHKIR-NEXT:       DeclareGlobalVarInst "sub": string
// CHKIR-NEXT:       DeclareGlobalVarInst "and": string
// CHKIR-NEXT:       DeclareGlobalVarInst "or": string
// CHKIR-NEXT:       DeclareGlobalVarInst "xor": string
// CHKIR-NEXT:        DeclareGlobalVarInst "not": string
// CHKIR-NEXT:        DeclareGlobalVarInst "neg": string
// CHKIR-NEXT:  %12 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %add(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %12: untypedFunction, globalObject: object, "add": string
// CHKIR-NEXT:  %14 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %shl(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %14: untypedFunction, globalObject: object, "shl": string
// CHKIR-NEXT:  %16 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %asr(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %16: untypedFunction, globalObject: object, "asr": string
// CHKIR-NEXT:  %18 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %div(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %18: untypedFunction, globalObject: object, "div": string
// CHKIR-NEXT:  %20 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %mul(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %20: untypedFunction, globalObject: object, "mul": string
// CHKIR-NEXT:  %22 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %rem(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %22: untypedFunction, globalObject: object, "rem": string
// CHKIR-NEXT:  %24 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %sub(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %24: untypedFunction, globalObject: object, "sub": string
// CHKIR-NEXT:  %26 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %and(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %26: untypedFunction, globalObject: object, "and": string
// CHKIR-NEXT:  %28 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %or(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %28: untypedFunction, globalObject: object, "or": string
// CHKIR-NEXT:  %30 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %xor(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %30: untypedFunction, globalObject: object, "xor": string
// CHKIR-NEXT:  %32 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %not(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %32: untypedFunction, globalObject: object, "not": string
// CHKIR-NEXT:  %34 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %neg(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %34: untypedFunction, globalObject: object, "neg": string
// CHKIR-NEXT:        ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKIR:function add(): string|number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: number
// CHKIR-NEXT:  %4 = BinaryAddInst (:string|number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:string|number) 1: number, %4: string|number|bigint
// CHKIR-NEXT:       ReturnInst %5: string|number
// CHKIR-NEXT:function_end

// CHKIR:function shl(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryLeftShiftInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function asr(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryRightShiftInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function div(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryDivideInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function mul(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: number
// CHKIR-NEXT:  %4 = BinaryMultiplyInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function rem(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryModuloInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function sub(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "a": string
// CHKIR-NEXT:  %1 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %2 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 0: number
// CHKIR-NEXT:  %3 = BinarySubtractInst (:number|bigint) %0: any, %2: any
// CHKIR-NEXT:  %4 = BinaryAddInst (:number) 1: number, %3: number|bigint
// CHKIR-NEXT:       ReturnInst %4: number
// CHKIR-NEXT:function_end

// CHKIR:function and(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryAndInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function or(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryOrInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function xor(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 2: number
// CHKIR-NEXT:  %2 = TryLoadGlobalPropertyInst (:any) globalObject: object, "BigInt": string
// CHKIR-NEXT:  %3 = CallInst (:any) %2: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHKIR-NEXT:  %4 = BinaryXorInst (:number|bigint) %1: any, %3: any
// CHKIR-NEXT:  %5 = BinaryAddInst (:number) 1: number, %4: number|bigint
// CHKIR-NEXT:       ReturnInst %5: number
// CHKIR-NEXT:function_end

// CHKIR:function not(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "a": string
// CHKIR-NEXT:  %1 = UnaryTildeInst (:number|bigint) %0: any
// CHKIR-NEXT:  %2 = BinaryAddInst (:number) 1: number, %1: number|bigint
// CHKIR-NEXT:       ReturnInst %2: number
// CHKIR-NEXT:function_end

// CHKIR:function neg(): number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "a": string
// CHKIR-NEXT:  %1 = UnaryMinusInst (:number|bigint) %0: any
// CHKIR-NEXT:  %2 = BinaryAddInst (:number) 1: number, %1: number|bigint
// CHKIR-NEXT:       ReturnInst %2: number
// CHKIR-NEXT:function_end
