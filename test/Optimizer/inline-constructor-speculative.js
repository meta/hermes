/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Test that construction setup instructions like CreateThis and
// GetConstructedObject can be simplified even when inlining is speculative.
function foo(sink) {
  function newMyCons(){
    return new MyCons();
  }
  sink(newMyCons);

  function newMyClass(){
    return new MyClass();
  }
  sink(newMyClass);

  // Create an ordinary function, which should receive an object as 'this'.
  let MyCons = function () {
    "inline";
    sink(this);
  }

  // Ensure MyClass is a derived class to test the case where CreateThis
  // produces undefined.
  class MyClass extends MyCons {
    constructor() {
      "inline";
      super();
      sink(this);
    }
  }
};

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:       DeclareGlobalVarInst "foo": string
// CHECK-NEXT:  %1 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %foo(): functionCode(untyped)
// CHECK-NEXT:       StorePropertyLooseInst %1: untypedFunction, globalObject: object, "foo": string
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [sink: any, MyCons: undefined|untypedFunction, MyClass: undefined|untypedFunction, ?MyClass: untypedFunction]

// CHECK:function foo(sink: any): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  %1 = LoadParamInst (:any) %sink: any
// CHECK-NEXT:       StoreFrameInst %0: environment, %1: any, [%VS0.sink]: any
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.MyCons]: undefined|untypedFunction
// CHECK-NEXT:       StoreFrameInst %0: environment, undefined: undefined, [%VS0.MyClass]: undefined|untypedFunction
// CHECK-NEXT:  %5 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %newMyCons(): functionCode(untyped)
// CHECK-NEXT:  %6 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %newMyClass(): functionCode(untyped)
// CHECK-NEXT:  %7 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %5: untypedFunction
// CHECK-NEXT:  %8 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: untypedFunction
// CHECK-NEXT:  %9 = CreateFunctionInst (:untypedFunction) %0: environment, %VS0: any, %MyCons(): functionCode(untyped)
// CHECK-NEXT:        StoreFrameInst %0: environment, %9: untypedFunction, [%VS0.MyCons]: undefined|untypedFunction
// CHECK-NEXT:  %11 = AllocStackInst (:object) $?anon_0_clsPrototype: any
// CHECK-NEXT:  %12 = CreateClassInst (:untypedFunction) %0: environment, %VS0: any, %MyClass(): functionCode(untyped), %9: untypedFunction, %11: object
// CHECK-NEXT:        StoreFrameInst %0: environment, %12: untypedFunction, [%VS0.?MyClass]: untypedFunction
// CHECK-NEXT:        StoreFrameInst %0: environment, %12: untypedFunction, [%VS0.MyClass]: undefined|untypedFunction
// CHECK-NEXT:        ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function newMyCons(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:undefined|untypedFunction) %0: environment, [%VS0.MyCons]: undefined|untypedFunction
// CHECK-NEXT:  %2 = CreateThisInst (:object) %1: undefined|untypedFunction, %1: undefined|untypedFunction, empty: any
// CHECK-NEXT:  %3 = TypeOfIsInst (:boolean) %1: undefined|untypedFunction, typeOfIs(Function)
// CHECK-NEXT:       CondBranchInst %3: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       ThrowTypeErrorInst "Trying to call a non-function": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %6 = LoadFrameInst (:any) %0: environment, [%VS0.sink]: any
// CHECK-NEXT:  %7 = CallInst (:any) %6: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %2: object
// CHECK-NEXT:       ReturnInst %2: object
// CHECK-NEXT:function_end

// CHECK:function newMyClass(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadFrameInst (:undefined|untypedFunction) %0: environment, [%VS0.MyClass]: undefined|untypedFunction
// CHECK-NEXT:  %2 = CreateThisInst (:undefined|object) %1: undefined|untypedFunction, %1: undefined|untypedFunction, empty: any
// CHECK-NEXT:  %3 = TypeOfIsInst (:boolean) %1: undefined|untypedFunction, typeOfIs(Function)
// CHECK-NEXT:       CondBranchInst %3: boolean, %BB2, %BB1
// CHECK-NEXT:%BB1:
// CHECK-NEXT:       ThrowTypeErrorInst "Trying to call a non-function": string
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %6 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.?MyClass]: untypedFunction
// CHECK-NEXT:  %7 = LoadParentNoTrapsInst (:null|object) %6: untypedFunction
// CHECK-NEXT:  %8 = CreateThisInst (:undefined|object) %7: null|object, %1: undefined|untypedFunction, empty: any
// CHECK-NEXT:  %9 = CallInst (:any) %7: null|object, empty: any, false: boolean, empty: any, %1: undefined|untypedFunction, %8: undefined|object
// CHECK-NEXT:  %10 = GetConstructedObjectInst (:object) %8: undefined|object, %9: any
// CHECK-NEXT:        ThrowIfThisInitializedInst empty: empty
// CHECK-NEXT:  %12 = LoadFrameInst (:any) %0: environment, [%VS0.sink]: any
// CHECK-NEXT:  %13 = CallInst (:any) %12: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %10: object
// CHECK-NEXT:        ReturnInst %10: object
// CHECK-NEXT:function_end

// CHECK:function MyCons(): undefined
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:  %1 = CoerceThisNSInst (:object) %0: any
// CHECK-NEXT:  %2 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %3 = LoadFrameInst (:any) %2: environment, [%VS0.sink]: any
// CHECK-NEXT:  %4 = CallInst (:any) %3: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %1: object
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:derived constructor MyClass(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  %2 = LoadFrameInst (:untypedFunction) %0: environment, [%VS0.?MyClass]: untypedFunction
// CHECK-NEXT:  %3 = LoadParentNoTrapsInst (:null|object) %2: untypedFunction
// CHECK-NEXT:  %4 = CreateThisInst (:undefined|object) %3: null|object, %1: object, empty: any
// CHECK-NEXT:  %5 = CallInst (:any) %3: null|object, empty: any, false: boolean, empty: any, %1: object, %4: undefined|object
// CHECK-NEXT:  %6 = GetConstructedObjectInst (:object) %4: undefined|object, %5: any
// CHECK-NEXT:       ThrowIfThisInitializedInst empty: empty
// CHECK-NEXT:  %8 = LoadFrameInst (:any) %0: environment, [%VS0.sink]: any
// CHECK-NEXT:  %9 = CallInst (:any) %8: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %6: object
// CHECK-NEXT:        ReturnInst %6: object
// CHECK-NEXT:function_end
