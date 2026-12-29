/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -dump-ir %s | %FileCheckOrRegen --check-prefix=CHKIR  --match-full-lines %s
// RUN: %hermes -O -dump-bytecode %s | %FileCheckOrRegen --check-prefix=CHKBC  --match-full-lines %s

// Strick equality check on int32 and int32
function test_int_int(x, y) {
  x = x | 0;
  y = y | 0;
  if (x === y) {
    return x;
  } else {
    return undefined;
  }
}

// Strick equality check on int32 and uint32
function test_int_uint(x, y) {
  x = x | 0;
  y = y >>> 0;
  if (x === y) {
    return x;
  } else {
    return undefined;
  }
}

// Strick equality check on uint32 and uint32
function test_uint_uint(x, y) {
  x = x >>> 0;
  y = y >>> 0;
  if (x === y) {
    return x;
  } else {
    return undefined;
  }
}

// Strick equality check on values that could be int
function test_could_be_int(func) {
  var x = func() * 100;
  var a = func() ? (x | 0) : undefined;
  var b = x >>> 0;
  if (a === b) {
    return x;
  } else {
    return undefined;
  }
}

// Auto-generated content below. Please do not modify manually.

// CHKIR:function global(): undefined
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:       DeclareGlobalVarInst "test_int_int": string
// CHKIR-NEXT:       DeclareGlobalVarInst "test_int_uint": string
// CHKIR-NEXT:       DeclareGlobalVarInst "test_uint_uint": string
// CHKIR-NEXT:       DeclareGlobalVarInst "test_could_be_int": string
// CHKIR-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_int_int(): functionCode(untyped)
// CHKIR-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "test_int_int": string
// CHKIR-NEXT:  %6 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_int_uint(): functionCode(untyped)
// CHKIR-NEXT:       StorePropertyLooseInst %6: untypedFunction, globalObject: object, "test_int_uint": string
// CHKIR-NEXT:  %8 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_uint_uint(): functionCode(untyped)
// CHKIR-NEXT:       StorePropertyLooseInst %8: untypedFunction, globalObject: object, "test_uint_uint": string
// CHKIR-NEXT:  %10 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test_could_be_int(): functionCode(untyped)
// CHKIR-NEXT:        StorePropertyLooseInst %10: untypedFunction, globalObject: object, "test_could_be_int": string
// CHKIR-NEXT:        ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKIR:function test_int_int(x: any, y: any): undefined|int32
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHKIR-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHKIR-NEXT:  %2 = AsInt32Inst (:int32) %0: any
// CHKIR-NEXT:  %3 = AsInt32Inst (:int32) %1: any
// CHKIR-NEXT:  %4 = FEqualInst (:boolean) %2: int32, %3: int32
// CHKIR-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHKIR-NEXT:%BB1:
// CHKIR-NEXT:       ReturnInst %2: int32
// CHKIR-NEXT:%BB2:
// CHKIR-NEXT:       ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKIR:function test_int_uint(x: any, y: any): undefined|int32
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHKIR-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHKIR-NEXT:  %2 = AsInt32Inst (:int32) %0: any
// CHKIR-NEXT:  %3 = AsUint32Inst (:uint32) %1: any
// CHKIR-NEXT:  %4 = FEqualInst (:boolean) %2: int32, %3: uint32
// CHKIR-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHKIR-NEXT:%BB1:
// CHKIR-NEXT:       ReturnInst %2: int32
// CHKIR-NEXT:%BB2:
// CHKIR-NEXT:       ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKIR:function test_uint_uint(x: any, y: any): undefined|uint32
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = LoadParamInst (:any) %x: any
// CHKIR-NEXT:  %1 = LoadParamInst (:any) %y: any
// CHKIR-NEXT:  %2 = AsUint32Inst (:uint32) %0: any
// CHKIR-NEXT:  %3 = AsUint32Inst (:uint32) %1: any
// CHKIR-NEXT:  %4 = FEqualInst (:boolean) %2: uint32, %3: uint32
// CHKIR-NEXT:       CondBranchInst %4: boolean, %BB1, %BB2
// CHKIR-NEXT:%BB1:
// CHKIR-NEXT:       ReturnInst %2: uint32
// CHKIR-NEXT:%BB2:
// CHKIR-NEXT:       ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKIR:function test_could_be_int(func: any): undefined|number
// CHKIR-NEXT:%BB0:
// CHKIR-NEXT:  %0 = LoadParamInst (:any) %func: any
// CHKIR-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHKIR-NEXT:  %2 = BinaryMultiplyInst (:number) %1: any, 100: uint31
// CHKIR-NEXT:  %3 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHKIR-NEXT:       CondBranchInst %3: any, %BB1, %BB2
// CHKIR-NEXT:%BB1:
// CHKIR-NEXT:  %5 = AsInt32Inst (:int32) %2: number
// CHKIR-NEXT:       BranchInst %BB2
// CHKIR-NEXT:%BB2:
// CHKIR-NEXT:  %7 = PhiInst (:undefined|int32) %5: int32, %BB1, undefined: undefined, %BB0
// CHKIR-NEXT:  %8 = AsUint32Inst (:uint32) %2: number
// CHKIR-NEXT:  %9 = BinaryStrictlyEqualInst (:boolean) %7: undefined|int32, %8: uint32
// CHKIR-NEXT:        CondBranchInst %9: boolean, %BB3, %BB4
// CHKIR-NEXT:%BB3:
// CHKIR-NEXT:        ReturnInst %2: number
// CHKIR-NEXT:%BB4:
// CHKIR-NEXT:        ReturnInst undefined: undefined
// CHKIR-NEXT:function_end

// CHKBC:Bytecode File Information:
// CHKBC-NEXT:  Bytecode version number: {{.*}}
// CHKBC-NEXT:  Source hash: {{.*}}
// CHKBC-NEXT:  Function count: 5
// CHKBC-NEXT:  String count: 5
// CHKBC-NEXT:  BigInt count: 0
// CHKBC-NEXT:  String Kind Entry count: 2
// CHKBC-NEXT:  RegExp count: 0
// CHKBC-NEXT:  StringSwitchImm count: 0
// CHKBC-NEXT:  Key buffer size (bytes): 0
// CHKBC-NEXT:  Value buffer size (bytes): 0
// CHKBC-NEXT:  Shape table count: 1
// CHKBC-NEXT:  Segment ID: 0
// CHKBC-NEXT:  CommonJS module count: 0
// CHKBC-NEXT:  CommonJS module count (static): 0
// CHKBC-NEXT:  Function source count: 0
// CHKBC-NEXT:  Bytecode options:
// CHKBC-NEXT:    staticBuiltins: 0
// CHKBC-NEXT:    cjsModulesStaticallyResolved: 0

// CHKBC:Global String Table:
// CHKBC-NEXT:s0[ASCII, 0..5]: global
// CHKBC-NEXT:i1[ASCII, 6..19] #56AD2899: test_uint_uint
// CHKBC-NEXT:i2[ASCII, 19..31] #738B3606: test_int_uint
// CHKBC-NEXT:i3[ASCII, 31..42] #B424DF91: test_int_int
// CHKBC-NEXT:i4[ASCII, 42..58] #7CF5E44C: test_could_be_int

// CHKBC:Object Shape Table:
// CHKBC-NEXT:0[0, 0]

// CHKBC:Function<global>(1 params, 3 registers, 0 numbers, 1 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x0000
// CHKBC-NEXT:    DeclareGlobalVar  "test_int_int"
// CHKBC-NEXT:    DeclareGlobalVar  "test_int_uint"
// CHKBC-NEXT:    DeclareGlobalVar  "test_uint_uint"
// CHKBC-NEXT:    DeclareGlobalVar  "test_could_be_int"
// CHKBC-NEXT:    GetGlobalObject   r2
// CHKBC-NEXT:    LoadConstUndefined r0
// CHKBC-NEXT:    CreateClosure     r1, r0, Function<test_int_int>
// CHKBC-NEXT:    PutByIdLoose      r2, r1, 0, "test_int_int"
// CHKBC-NEXT:    CreateClosure     r1, r0, Function<test_int_uint>
// CHKBC-NEXT:    PutByIdLoose      r2, r1, 1, "test_int_uint"
// CHKBC-NEXT:    CreateClosure     r1, r0, Function<test_uint_uint>
// CHKBC-NEXT:    PutByIdLoose      r2, r1, 2, "test_uint_uint"
// CHKBC-NEXT:    CreateClosure     r1, r0, Function<test_could_be_int>
// CHKBC-NEXT:    PutByIdLoose      r2, r1, 3, "test_could_be_int"
// CHKBC-NEXT:    Ret               r0

// CHKBC:Function<test_int_int>(3 params, 4 registers, 2 numbers, 1 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x001d
// CHKBC-NEXT:    LoadParam         r3, 1
// CHKBC-NEXT:    ToInt32           r1, r3
// CHKBC-NEXT:    LoadParam         r3, 2
// CHKBC-NEXT:    ToInt32           r0, r3
// CHKBC-NEXT:    JStrictEqual      L1, r1, r0
// CHKBC-NEXT:    LoadConstUndefined r2
// CHKBC-NEXT:    Ret               r2
// CHKBC-NEXT:L1:
// CHKBC-NEXT:    Ret               r1

// CHKBC:Function<test_int_uint>(3 params, 4 registers, 2 numbers, 1 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x0028
// CHKBC-NEXT:    LoadParam         r3, 1
// CHKBC-NEXT:    ToInt32           r1, r3
// CHKBC-NEXT:    LoadParam         r3, 2
// CHKBC-NEXT:    ToUint32          r0, r3
// CHKBC-NEXT:    JStrictEqual      L1, r1, r0
// CHKBC-NEXT:    LoadConstUndefined r2
// CHKBC-NEXT:    Ret               r2
// CHKBC-NEXT:L1:
// CHKBC-NEXT:    Ret               r1

// CHKBC:Function<test_uint_uint>(3 params, 4 registers, 2 numbers, 1 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x0033
// CHKBC-NEXT:    LoadParam         r3, 1
// CHKBC-NEXT:    ToUint32          r1, r3
// CHKBC-NEXT:    LoadParam         r3, 2
// CHKBC-NEXT:    ToUint32          r0, r3
// CHKBC-NEXT:    JStrictEqual      L1, r1, r0
// CHKBC-NEXT:    LoadConstUndefined r2
// CHKBC-NEXT:    Ret               r2
// CHKBC-NEXT:L1:
// CHKBC-NEXT:    Ret               r1

// CHKBC:Function<test_could_be_int>(2 params, 14 registers, 2 numbers, 2 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x003e
// CHKBC-NEXT:    LoadParam         r4, 1
// CHKBC-NEXT:    LoadConstUndefined r3
// CHKBC-NEXT:    Call1             r5, r4, r3
// CHKBC-NEXT:    LoadConstUInt8    r0, 100
// CHKBC-NEXT:    Mul               r0, r5, r0
// CHKBC-NEXT:    Call1             r4, r4, r3
// CHKBC-NEXT:    LoadConstUndefined r2
// CHKBC-NEXT:    JmpFalse          L1, r4
// CHKBC-NEXT:    ToInt32           r2, r0
// CHKBC-NEXT:L1:
// CHKBC-NEXT:    ToUint32          r1, r0
// CHKBC-NEXT:    JStrictEqual      L2, r2, r1
// CHKBC-NEXT:    Ret               r3
// CHKBC-NEXT:L2:
// CHKBC-NEXT:    Ret               r0

// CHKBC:Debug filename table:
// CHKBC-NEXT:  0: {{.*}}int-strict-equality.js

// CHKBC:Debug file table:
// CHKBC-NEXT:  source table offset 0x0000: filename id 0

// CHKBC:Debug source table:
// CHKBC-NEXT:  0x0000  function idx 0, starts at line 12 col 1
// CHKBC-NEXT:    bc 0: line 12 col 1
// CHKBC-NEXT:    bc 5: line 12 col 1
// CHKBC-NEXT:    bc 10: line 12 col 1
// CHKBC-NEXT:    bc 15: line 12 col 1
// CHKBC-NEXT:    bc 29: line 12 col 1
// CHKBC-NEXT:    bc 40: line 12 col 1
// CHKBC-NEXT:    bc 51: line 12 col 1
// CHKBC-NEXT:    bc 62: line 12 col 1
// CHKBC-NEXT:  0x001d  function idx 1, starts at line 12 col 1
// CHKBC-NEXT:    bc 3: line 13 col 7
// CHKBC-NEXT:    bc 9: line 14 col 7
// CHKBC-NEXT:  0x0028  function idx 2, starts at line 23 col 1
// CHKBC-NEXT:    bc 3: line 24 col 7
// CHKBC-NEXT:    bc 9: line 25 col 7
// CHKBC-NEXT:  0x0033  function idx 3, starts at line 34 col 1
// CHKBC-NEXT:    bc 3: line 35 col 7
// CHKBC-NEXT:    bc 9: line 36 col 7
// CHKBC-NEXT:  0x003e  function idx 4, starts at line 45 col 1
// CHKBC-NEXT:    bc 5: line 46 col 15
// CHKBC-NEXT:    bc 12: line 46 col 11
// CHKBC-NEXT:    bc 16: line 47 col 15
// CHKBC-NEXT:    bc 25: line 47 col 21
// CHKBC-NEXT:    bc 28: line 48 col 11
// CHKBC-NEXT:  0x0052  end of debug source table
