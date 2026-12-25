/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -dump-ir %s -O | %FileCheckOrRegen %s --match-full-lines

// A bundle creates every module wrapper in the global function, but creating a
// function does not pass any types to it. Check that types still flow through
// known calls and captured variables inside each wrapper, and that they do not
// mix between wrappers.

'use strict';

// Known call from a sibling, and a captured variable.
register(function numbers() {
  var total = 0;
  function add(x) {
    'noinline';
    total += x;
    return total;
  }
  return function () {
    return add(1);
  };
});

register(function strings() {
  var total = '';
  function add(x) {
    'noinline';
    total += x;
    return total;
  }
  return function () {
    return add('a');
  };
});

// Known calls from the same function that creates the closure. The number
// returned by the innermost function has to reach the outermost one, so all of
// them have to be inferred together.
register(function nestedCalls() {
  function first() {
    'noinline';
    function second() {
      'noinline';
      function third() {
        'noinline';
        function fourth() {
          'noinline';
          return 1;
        }
        return fourth() + fourth();
      }
      return third() + third();
    }
    return second() + second();
  }
  return first() + first();
});

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = TryLoadGlobalPropertyInst (:any) globalObject: object, "register": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %numbers(): functionCode(untyped)
// CHECK-NEXT:  %2 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %1: untypedFunction
// CHECK-NEXT:  %3 = TryLoadGlobalPropertyInst (:any) globalObject: object, "register": string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %strings(): functionCode(untyped)
// CHECK-NEXT:  %5 = CallInst (:any) %3: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %4: untypedFunction
// CHECK-NEXT:  %6 = TryLoadGlobalPropertyInst (:any) globalObject: object, "register": string
// CHECK-NEXT:  %7 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %nestedCalls(): functionCode(untyped)
// CHECK-NEXT:  %8 = CallInst (:any) %6: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %7: untypedFunction
// CHECK-NEXT:       ReturnInst %8: any
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [total: number, add: untypedFunction]

// CHECK:function numbers(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %add(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS0.add]: untypedFunction
// CHECK-NEXT:       StoreFrameInst %0: environment, 0: number, [%VS0.total]: number
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %4: untypedFunction
// CHECK-NEXT:function_end

// CHECK:scope %VS1 [total: string, add: untypedFunction]

// CHECK:function strings(): untypedFunction
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS1: any, empty: any
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) %0: environment, %VS1: any, %"add 1#"(): functionCode(untyped)
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: untypedFunction, [%VS1.add]: untypedFunction
// CHECK-NEXT:       StoreFrameInst %0: environment, "": string, [%VS1.total]: string
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) %0: environment, %VS1: any, %" 1#"(): functionCode(untyped)
// CHECK-NEXT:       ReturnInst %4: untypedFunction
// CHECK-NEXT:function_end

// CHECK:function nestedCalls(): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %first(): functionCode(untyped)
// CHECK-NEXT:  %1 = CallInst (:number) %0: untypedFunction, %first(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %2 = CallInst (:number) %0: untypedFunction, %first(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %3 = FAddInst (:number) %1: number, %2: number
// CHECK-NEXT:       ReturnInst %3: number
// CHECK-NEXT:function_end

// CHECK:function add(x: number): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:number) %0: environment, [%VS0.total]: number
// CHECK-NEXT:  %2 = FAddInst (:number) %1: number, 1: number
// CHECK-NEXT:       StoreFrameInst %0: environment, %2: number, [%VS0.total]: number
// CHECK-NEXT:       ReturnInst %2: number
// CHECK-NEXT:function_end

// CHECK:function ""(): number
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.add]: untypedFunction
// CHECK-NEXT:  %2 = CallInst (:number) %1: untypedFunction, %add(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: number, 1: number
// CHECK-NEXT:       ReturnInst %2: number
// CHECK-NEXT:function_end

// CHECK:function "add 1#"(x: string): string [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:string) %0: environment, [%VS1.total]: string
// CHECK-NEXT:  %2 = StringConcatInst (:string) %1: string, "a": string
// CHECK-NEXT:       StoreFrameInst %0: environment, %2: string, [%VS1.total]: string
// CHECK-NEXT:       ReturnInst %2: string
// CHECK-NEXT:function_end

// CHECK:function " 1#"(): string
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:untypedFunction) %0: environment, [%VS1.add]: untypedFunction
// CHECK-NEXT:  %2 = CallInst (:string) %1: untypedFunction, %"add 1#"(): functionCode(untyped), true: boolean, %0: environment, undefined: undefined, 0: number, "a": string
// CHECK-NEXT:       ReturnInst %2: string
// CHECK-NEXT:function_end

// CHECK:function first(): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %second(): functionCode(untyped)
// CHECK-NEXT:  %1 = CallInst (:number) %0: untypedFunction, %second(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %2 = CallInst (:number) %0: untypedFunction, %second(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %3 = FAddInst (:number) %1: number, %2: number
// CHECK-NEXT:       ReturnInst %3: number
// CHECK-NEXT:function_end

// CHECK:function second(): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %third(): functionCode(untyped)
// CHECK-NEXT:  %1 = CallInst (:number) %0: untypedFunction, %third(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %2 = CallInst (:number) %0: untypedFunction, %third(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:       ReturnInst 4: number
// CHECK-NEXT:function_end

// CHECK:function third(): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %fourth(): functionCode(untyped)
// CHECK-NEXT:  %1 = CallInst (:number) %0: untypedFunction, %fourth(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:  %2 = CallInst (:number) %0: untypedFunction, %fourth(): functionCode(untyped), true: boolean, empty: any, undefined: undefined, 0: number
// CHECK-NEXT:       ReturnInst 2: number
// CHECK-NEXT:function_end

// CHECK:function fourth(): number [allCallsitesKnownInStrictMode]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       ReturnInst 1: number
// CHECK-NEXT:function_end
