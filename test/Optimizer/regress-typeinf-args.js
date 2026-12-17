/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines
// RUN: %shermes -dump-ir %s -Xcustom-opt=functionanalysis,typeinference

// Make sure all of these terminate in both pipelines we test here.

'use strict';

function test1() {
  function f(x) {
    return f(x);
  }
}

function test2() {
  function f1(p1) {
    if (x || y) {
    }
    return p1;
  }
  function f2() {
    f1();
  }
  function f3() {
    var v1;
    for (;;) {
      v1 = f1(v1);
    }
  }
  function f4() {
    f3();
  }
}

function test3() {
  function f1(p1) {
    return p1;
  }
  return function f3() {
    var v1 = f1(v1);
  };
}

function test4(f) {
  return foo(function(p) {
    throw p;
  });
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "test1": string
// CHECK-NEXT:       DeclareGlobalVarInst "test2": string
// CHECK-NEXT:       DeclareGlobalVarInst "test3": string
// CHECK-NEXT:       DeclareGlobalVarInst "test4": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test1(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %4: untypedFunction, globalObject: object, "test1": string
// CHECK-NEXT:  %6 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test2(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %6: untypedFunction, globalObject: object, "test2": string
// CHECK-NEXT:  %8 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test3(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %8: untypedFunction, globalObject: object, "test3": string
// CHECK-NEXT:  %10 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %test4(): functionCode(untyped)
// CHECK-NEXT:        StorePropertyStrictInst %10: untypedFunction, globalObject: object, "test4": string
// CHECK-NEXT:        ReturnInst "use strict": string
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [f: untypedFunction]

// CHECK:function test1(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %f(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.f]: untypedFunction
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test2(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function test3(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %"f3 1#"(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %0: untypedFunction
// CHECK-NEXT:function_end

// CHECK:function test4(f: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "foo": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %""(): functionCode(untyped)
// CHECK-NEXT:  %2 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %1: untypedFunction
// CHECK-NEXT:       ReturnInst %2: any
// CHECK-NEXT:function_end

// CHECK:function f(x: any): any [allCallsitesKnownInStrictMode,unreachable]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       UnreachableInst
// CHECK-NEXT:function_end

// CHECK:function "f3 1#"(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function ""(p: any): any [noReturn]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:       ThrowInst %0: any
// CHECK-NEXT:function_end
