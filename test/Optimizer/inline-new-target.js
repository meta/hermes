/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

'use strict'

function outer(a, b) {
    // This can be inlined even though it uses new.target, since it is never
    // invoked as a constructor.
    function f1() {
        return new.target;
    }
    return f1();
}

function outer2(){
    // This will be inlined even though the closure escapes, since it is marked
    // 'inline'.
    function foo(){
      'inline'
      return new.target;
    }
    function bar(){
      return new foo();
    }
    return new bar();
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "outer": string
// CHECK-NEXT:       DeclareGlobalVarInst "outer2": string
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %outer(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %2: untypedFunction, globalObject: object, "outer": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %outer2(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %4: untypedFunction, globalObject: object, "outer2": string
// CHECK-NEXT:       ReturnInst "use strict": string
// CHECK-NEXT:function_end

// CHECK:function outer(a: any, b: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [foo: untypedFunction]

// CHECK:function outer2(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %foo(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.foo]: untypedFunction
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %bar(): functionCode(untyped)
// CHECK-NEXT:  %4 = LoadPropertyInst (:any) %3: untypedFunction, "prototype": string
// CHECK-NEXT:  %5 = LoadPropertyInst (:any) %1: untypedFunction, "prototype": string
// CHECK-NEXT:       ReturnInst %1: untypedFunction
// CHECK-NEXT:function_end

// CHECK:function foo(): undefined|object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetNewTargetInst (:undefined|object) %new.target: undefined|object
// CHECK-NEXT:       ReturnInst %0: undefined|object
// CHECK-NEXT:function_end

// CHECK:function bar(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.foo]: untypedFunction
// CHECK-NEXT:  %2 = LoadPropertyInst (:any) %1: untypedFunction, "prototype": string
// CHECK-NEXT:       ReturnInst %1: untypedFunction
// CHECK-NEXT:function_end
