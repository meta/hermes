/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O0 -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Untyped code has the FunctionCode type functionCode(untyped). Its closures
// are untypedFunction, with the async or generator flag of the code's IR
// function class, and so is the CreateClassInst of a legacy class.

function u(x) {}
function* g() {}
async function a() {}
class K {
  constructor(x) {}
}

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [K: any, K#1: any, ?K.prototype: object, ?K: object]

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:       DeclareGlobalVarInst "u": string
// CHECK-NEXT:       DeclareGlobalVarInst "g": string
// CHECK-NEXT:       DeclareGlobalVarInst "a": string
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.K]: any
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %u(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %5: untypedFunction, globalObject: object, "u": string
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction(generator)) %0: environment, %VS0: any, %g(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %7: untypedFunction(generator), globalObject: object, "g": string
// CHECK-NEXT:  %9 = CreateFunctionInst (:untypedFunction(async)) %0: environment, %VS0: any, %a(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyLooseInst %9: untypedFunction(async), globalObject: object, "a": string
// CHECK-NEXT:  %11 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:        StoreStackInst undefined: undefined, %11: any
// CHECK-NEXT:        StoreFrameInst %0: environment, undefined: undefined, [%VS0.K#1]: any
// CHECK-NEXT:  %14 = AllocStackInst (:object) $?anon_1_clsPrototype: any
// CHECK-NEXT:  %15 = CreateClassInst (:untypedFunction) %0: environment, %VS0: any, %K(): functionCode(untyped), empty: any, %14: object
// CHECK-NEXT:  %16 = LoadStackInst (:object) %14: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %15: untypedFunction, [%VS0.K#1]: any
// CHECK-NEXT:        StoreFrameInst %0: environment, %15: untypedFunction, [%VS0.?K]: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %16: object, [%VS0.?K.prototype]: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %15: untypedFunction, [%VS0.K]: any
// CHECK-NEXT:  %21 = LoadStackInst (:any) %11: any
// CHECK-NEXT:        ReturnInst %21: any
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [x: any]

// CHECK:function u(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS1: any, %0: environment
// CHECK-NEXT:  %2 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %2: any, [%VS1.x]: any
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function g(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS0: any, %"g 1#"(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %2: object
// CHECK-NEXT:function_end

// CHECK:function a(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %2 = CreateGeneratorInst (:object) %1: environment, %VS0: any, %?anon_0_a(): functionCode(untyped)
// CHECK-NEXT:  %3 = GetBuiltinClosureInst (:object) [HermesBuiltin.spawnAsync]: number
// CHECK-NEXT:  %4 = CallInst (:any) %3: object, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: object
// CHECK-NEXT:       ReturnInst %4: any
// CHECK-NEXT:function_end

// CHECK:scope %VS2 [this: object, x: any]

// CHECK:base constructor K(x: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = CreateScopeInst (:environment) %VS2: any, %0: environment
// CHECK-NEXT:  %2 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %3 = LoadPropertyInst (:any) %2: object, "prototype": string
// CHECK-NEXT:  %4 = AllocObjectLiteralInst (:object) %3: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %4: object, [%VS2.this]: object
// CHECK-NEXT:  %6 = LoadParamInst (:any) %x: any
// CHECK-NEXT:       StoreFrameInst %1: environment, %6: any, [%VS2.x]: any
// CHECK-NEXT:  %8 = LoadFrameInst (:object) %1: environment, [%VS2.this]: object
// CHECK-NEXT:       ReturnInst %8: object
// CHECK-NEXT:function_end

// CHECK:scope %VS3 []

// CHECK:generator inner "g 1#"(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS3: any, %4: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst %1: any
// CHECK-NEXT:function_end

// CHECK:scope %VS4 []

// CHECK:generator inner ?anon_0_a(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = AllocStackInst (:boolean) $?anon_0_isReturn_prologue: any
// CHECK-NEXT:  %1 = ResumeGeneratorInst (:any) %0: boolean
// CHECK-NEXT:  %2 = LoadStackInst (:boolean) %0: boolean
// CHECK-NEXT:       CondBranchInst %2: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %5 = CreateScopeInst (:environment) %VS4: any, %4: environment
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst %1: any
// CHECK-NEXT:function_end
