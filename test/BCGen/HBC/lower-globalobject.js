/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -target=HBC -dump-ra -O %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHKRA %s
// RUN: %hermes -target=HBC -dump-bytecode -O %s | %FileCheckOrRegen --match-full-lines --check-prefix=CHKBC %s

var x;

function foo() {
  return x;
}

// Auto-generated content below. Please do not modify manually.

// CHKRA:function global(): undefined
// CHKRA-NEXT:%BB0:
// CHKRA-NEXT:                 DeclareGlobalVarInst "x": string
// CHKRA-NEXT:                 DeclareGlobalVarInst "foo": string
// CHKRA-NEXT:  {r1}      %2 = LIRGetGlobalObjectInst (:object)
// CHKRA-NEXT:  {np0}     %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHKRA-NEXT:  {r0}      %4 = CreateFunctionInst (:untypedFunction) {np0} %3: undefined, empty: any, %foo(): functionCode(untyped)
// CHKRA-NEXT:                 StorePropertyLooseInst {r0} %4: untypedFunction, {r1} %2: object, "foo": string
// CHKRA-NEXT:                 ReturnInst {np0} %3: undefined
// CHKRA-NEXT:function_end

// CHKRA:function foo(): any
// CHKRA-NEXT:%BB0:
// CHKRA-NEXT:  {r0}      %0 = LIRGetGlobalObjectInst (:object)
// CHKRA-NEXT:  {r0}      %1 = LoadPropertyInst (:any) {r0} %0: object, "x": string
// CHKRA-NEXT:                 ReturnInst {r0} %1: any
// CHKRA-NEXT:function_end

// CHKBC:Bytecode File Information:
// CHKBC-NEXT:  Bytecode version number: {{.*}}
// CHKBC-NEXT:  Source hash: {{.*}}
// CHKBC-NEXT:  Function count: 2
// CHKBC-NEXT:  String count: 3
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
// CHKBC-NEXT:i1[ASCII, 6..8] #9290584E: foo
// CHKBC-NEXT:i2[ASCII, 9..9] #0001E7F9: x

// CHKBC:Object Shape Table:
// CHKBC-NEXT:0[0, 0]

// CHKBC:Function<global>(1 params, 3 registers, 0 numbers, 1 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x0000
// CHKBC-NEXT:    DeclareGlobalVar  "x"
// CHKBC-NEXT:    DeclareGlobalVar  "foo"
// CHKBC-NEXT:    GetGlobalObject   r2
// CHKBC-NEXT:    LoadConstUndefined r0
// CHKBC-NEXT:    CreateClosure     r1, r0, Function<foo>
// CHKBC-NEXT:    PutByIdLoose      r2, r1, 0, "foo"
// CHKBC-NEXT:    Ret               r0

// CHKBC:Function<foo>(1 params, 1 registers, 0 numbers, 0 non-pointers):
// CHKBC-NEXT:Offset in debug table: source 0x000e
// CHKBC-NEXT:    GetGlobalObject   r0
// CHKBC-NEXT:    GetByIdShort      r0, r0, 0, "x"
// CHKBC-NEXT:    Ret               r0

// CHKBC:Debug filename table:
// CHKBC-NEXT:  0: {{.*}}lower-globalobject.js

// CHKBC:Debug file table:
// CHKBC-NEXT:  source table offset 0x0000: filename id 0

// CHKBC:Debug source table:
// CHKBC-NEXT:  0x0000  function idx 0, starts at line 11 col 1
// CHKBC-NEXT:    bc 0: line 11 col 1
// CHKBC-NEXT:    bc 5: line 11 col 1
// CHKBC-NEXT:    bc 19: line 11 col 1
// CHKBC-NEXT:  0x000e  function idx 1, starts at line 13 col 1
// CHKBC-NEXT:    bc 2: line 14 col 10
// CHKBC-NEXT:  0x0016  end of debug source table
