/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -Werror -O0 -typed -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// The FunctionCode operand of a typed function carries its signature, its
// closures get that signature as their type, and its header starts at the
// signature's return type. The signature of an async function or a generator
// returns the type of a call, object, so async functions whose annotations
// differ get the same closure type, and a call to one is an object. Untyped
// code has functionCode(untyped) and its closures are untypedFunction.

'use strict';

function main(): void {
  function f(x: number, y?: string): number {
    return x;
  }
  async function af(): number {
    return 1;
  }
  async function as(): string {
    return 's';
  }
  function* gf(x: number): number {
    yield x;
    return 2;
  }
  const aa = async (): number => 1;
  function u(x) {
    return x;
  }
  f(1);
  af();
  u(1);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:       StoreStackInst undefined: undefined, %1: any
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:  %4 = AllocTypedObjectInst (:object) empty: any
// CHECK-NEXT:  %5 = UnionNarrowTrustedInst (:exactObject()) %4: object
// CHECK-NEXT:  %6 = CallInst [njsf] (:any) %3: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: exactObject()
// CHECK-NEXT:       StoreStackInst %6: any, %1: any
// CHECK-NEXT:  %8 = LoadStackInst (:any) %1: any
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [exports: any, main: any]

// CHECK:function ""(exports: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %exports: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.exports]: any
// CHECK-NEXT:  %4 = CreateFunctionInst (:function(() => undefined)) %1: environment, %VS1: any, %main(): functionCode(() => undefined)
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: function(() => undefined), [%VS1.main]: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [?anon_0_this: any, ?anon_1_new.target: undefined|object, f: any, af: any, as: any, gf: any, aa: any, u: any]

// CHECK:function main(): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateScopeInst (:environment) %VS2: any, %1: environment
// CHECK-NEXT:       StoreFrameInst %2: environment, %0: any, [%VS2.?anon_0_this]: any
// CHECK-NEXT:  %4 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, %4: undefined|object, [%VS2.?anon_1_new.target]: undefined|object
// CHECK-NEXT:       StoreFrameInst %2: environment, undefined: undefined, [%VS2.aa]: any
// CHECK-NEXT:  %7 = CreateFunctionInst (:function((number, string=) => number)) %2: environment, %VS2: any, %f(): functionCode((number, string=) => number)
// CHECK-NEXT:       StoreFrameInst %2: environment, %7: function((number, string=) => number), [%VS2.f]: any
// CHECK-NEXT:  %9 = CreateFunctionInst (:function(async () => object)) %2: environment, %VS2: any, %af(): functionCode(async () => object)
// CHECK-NEXT:        StoreFrameInst %2: environment, %9: function(async () => object), [%VS2.af]: any
// CHECK-NEXT:  %11 = CreateFunctionInst (:function(async () => object)) %2: environment, %VS2: any, %as(): functionCode(async () => object)
// CHECK-NEXT:        StoreFrameInst %2: environment, %11: function(async () => object), [%VS2.as]: any
// CHECK-NEXT:  %13 = CreateFunctionInst (:function(generator (number) => object)) %2: environment, %VS2: any, %gf(): functionCode(generator (number) => object)
// CHECK-NEXT:        StoreFrameInst %2: environment, %13: function(generator (number) => object), [%VS2.gf]: any
// CHECK-NEXT:  %15 = CreateFunctionInst (:untypedFunction) %2: environment, %VS2: any, %u(): functionCode(untyped)
// CHECK-NEXT:        StoreFrameInst %2: environment, %15: untypedFunction, [%VS2.u]: any
// CHECK-NEXT:  %17 = CreateFunctionInst (:function(async () => object)) %2: environment, %VS2: any, %aa(): functionCode(async () => object)
// CHECK-NEXT:        StoreFrameInst %2: environment, %17: function(async () => object), [%VS2.aa]: any
// CHECK-NEXT:  %19 = LoadFrameInst (:any) %2: environment, [%VS2.f]: any
// CHECK-NEXT:  %20 = CheckedTypeCastInst (:function((number, string=) => number)) %19: any, type(function((number, string=) => number))
// CHECK-NEXT:  %21 = CallInst [njsf] (:number) %20: function((number, string=) => number), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHECK-NEXT:  %22 = LoadFrameInst (:any) %2: environment, [%VS2.af]: any
// CHECK-NEXT:  %23 = CheckedTypeCastInst (:function(async () => object)) %22: any, type(function(async () => object))
// CHECK-NEXT:  %24 = CallInst [njsf] (:object) %23: function(async () => object), empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:  %25 = LoadFrameInst (:any) %2: environment, [%VS2.u]: any
// CHECK-NEXT:  %26 = CheckedTypeCastInst (:untypedFunction) %25: any, type(untypedFunction)
// CHECK-NEXT:  %27 = CallInst [njsf] (:any) %26: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, 1: number
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS3 [x: any, y: any]

// CHECK:function f(x: number, y: undefined|string): number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS3: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: number, [%VS3.x]: any
// CHECK-NEXT:  %4 = LoadParamInst (:undefined|string) %y: undefined|string
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: undefined|string, [%VS3.y]: any
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %1: environment, [%VS3.x]: any
// CHECK-NEXT:  %7 = CheckedTypeCastInst (:number) %6: any, type(number)
// CHECK-NEXT:       ReturnInst %7: number
// CHECK-NEXT:function_end

// CHECK:function af(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS2: any, %?anon_0_af(): functionCode(() => any)
// CHECK-NEXT:  %3 = GetBuiltinClosureInst (:object) [HermesBuiltin.spawnAsync]: number
// CHECK-NEXT:  %4 = CallInst (:any) %3: object, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: object
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:function as(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS2: any, %?anon_0_as(): functionCode(() => any)
// CHECK-NEXT:  %3 = GetBuiltinClosureInst (:object) [HermesBuiltin.spawnAsync]: number
// CHECK-NEXT:  %4 = CallInst (:any) %3: object, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: object
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:function gf(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS2: any, %"gf 1#"(): functionCode((number) => any)
// CHECK-NEXT:       ReturnInst %2: object
// CHECK-NEXT:function_end

// CHECK:scope %VS4 [x: any]

// CHECK:function u(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS4: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS4.x]: any
// CHECK-NEXT:  %4 = LoadFrameInst (:any) %1: environment, [%VS4.x]: any
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:function aa(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS2: any, %?anon_0_aa(): functionCode(() => any)
// CHECK-NEXT:  %3 = GetBuiltinClosureInst (:object) [HermesBuiltin.spawnAsync]: number
// CHECK-NEXT:  %4 = CallInst (:any) %3: object, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: object
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:scope %VS5 []

// CHECK:generator inner ?anon_0_af(): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS5: any, %4: environment
// CHECK-NEXT:       ReturnInst 1: number
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst %1: any
// CHECK-NEXT:function_end

// CHECK:scope %VS6 []

// CHECK:generator inner ?anon_0_as(): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS6: any, %4: environment
// CHECK-NEXT:       ReturnInst "s": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst %1: any
// CHECK-NEXT:function_end

// CHECK:scope %VS7 [x: any]

// CHECK:generator inner "gf 1#"(x: number): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS7: any, %4: environment
// CHECK-NEXT:  %6 = LoadParamInst (:number) %x: number
// CHECK-NEXT:       StoreFrameInst %5: environment, %6: number, [%VS7.x]: any
// CHECK-NEXT:  %8 = LoadFrameInst (:any) %5: environment, [%VS7.x]: any
// CHECK-NEXT:  %9 = CheckedTypeCastInst (:number) %8: any, type(number)
// CHECK-NEXT:  %10 = AllocStackInst (:boolean) $?anon_1_isReturn: any
// CHECK-NEXT:        SaveAndYieldInst %9: number, false: boolean, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:        ReturnInst %1: any
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %13 = ResumeGeneratorInst (:any) %10: boolean
// CHECK-NEXT:  %14 = LoadStackInst (:boolean) %10: boolean
// CHECK-NEXT:        CondBranchInst %14: boolean, %BB5, %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:        ReturnInst 2: number
// CHECK-NEXT:%BB5:
// CHECK-NEXT:        ReturnInst %13: any
// CHECK-NEXT:function_end

// CHECK:scope %VS8 []

// CHECK:generator inner ?anon_0_aa(): any [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS2: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS8: any, %0: environment
// CHECK-NEXT:       ReturnInst 1: number
// CHECK-NEXT:function_end
