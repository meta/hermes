/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir %s -fno-inline | %FileCheckOrRegen --match-full-lines %s

"use strict";

function ctor_this_test() {
    function use_this(k) {
        this.k = k
        return this;
    }

    return new use_this(12)
}

function ctor_load_store_test() {
  function use_this(k) {
    this.k = k
  }

  function construct_use_this(){
    return new use_this(12)
  }

  return construct_use_this();
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "ctor_this_test": string
// CHECK-NEXT:       DeclareGlobalVarInst "ctor_load_store_test": string
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %ctor_this_test(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %2: untypedFunction, globalObject: object, "ctor_this_test": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %ctor_load_store_test(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyStrictInst %4: untypedFunction, globalObject: object, "ctor_load_store_test": string
// CHECK-NEXT:       ReturnInst "use strict": string
// CHECK-NEXT:function_end

// CHECK:function ctor_this_test(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %use_this(): functionCode(untyped)
// CHECK-NEXT:  %1 = LoadPropertyInst (:any) %0: untypedFunction, "prototype": string
// CHECK-NEXT:  %2 = AllocObjectLiteralInst (:object) %1: any
// CHECK-NEXT:  %3 = CallInst (:any) %0: untypedFunction, %use_this(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, %2: object, 12: number
// CHECK-NEXT:       ReturnInst %2: object
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [use_this: untypedFunction]

// CHECK:function ctor_load_store_test(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %"use_this 1#"(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.use_this]: untypedFunction
// CHECK-NEXT:  %3 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %construct_use_this(): functionCode(untyped)
// CHECK-NEXT:  %4 = CallInst (:object) %3: untypedFunction, %construct_use_this(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: number
// CHECK-NEXT:       ReturnInst %4: object
// CHECK-NEXT:function_end

// CHECK:function use_this(k: any): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %k: any
// CHECK-NEXT:       StorePropertyStrictInst %1: any, %0: any, "k": string
// CHECK-NEXT:       ReturnInst %0: any
// CHECK-NEXT:function_end

// CHECK:function "use_this 1#"(k: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %k: any
// CHECK-NEXT:       StorePropertyStrictInst %1: any, %0: any, "k": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function construct_use_this(): object [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.use_this]: untypedFunction
// CHECK-NEXT:  %2 = LoadPropertyInst (:any) %1: untypedFunction, "prototype": string
// CHECK-NEXT:  %3 = AllocObjectLiteralInst (:object) %2: any
// CHECK-NEXT:  %4 = CallInst (:undefined) %1: untypedFunction, %"use_this 1#"(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, %3: object, 12: number
// CHECK-NEXT:       ReturnInst %3: object
// CHECK-NEXT:function_end
