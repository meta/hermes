/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -dump-lra -O0 -Xg3 -Xes6-block-scoping %s | %FileCheckOrRegen %s --match-full-lines

(function () {
  var v1 = 0;
  function foo() {
    let v2 = 12;
    while (true) {
      class B {} // Class declaration forces while loop to create a new scope / environment.
      let v3 = 42;
      print(v3);
      print(v2 + 10);
      print(v1 + 20);
    }
  }
  foo();
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 []

// CHECK:function global(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = EvalCompilationDataInst empty: any, undefined: undefined, empty: any, empty: any, empty: any, empty: any, %VS0: any
// CHECK-NEXT:  {r2}      %1 = CreateScopeInst (:environment) %VS0: any, empty: any
// CHECK-NEXT:  {r1}      %2 = AllocStackInst (:any) $?anon_0_ret: any
// CHECK-NEXT:  {r3}      %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r1}      %4 = MovInst (:undefined) {r3} %3: undefined
// CHECK-NEXT:  {r3}      %5 = CreateFunctionInst (:untypedFunction) {r2} %1: environment, %VS0: any, %""(): functionCode(untyped)
// CHECK-NEXT:  {r4}      %6 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r5}      %7 = ImplicitMovInst (:undefined) {r4} %6: undefined
// CHECK-NEXT:  {r3}      %8 = HBCCallNInst (:any) {r3} %5: untypedFunction, empty: any, false: boolean, empty: any, undefined: undefined, {r4} %6: undefined
// CHECK-NEXT:  {r1}      %9 = MovInst (:any) {r3} %8: any
// CHECK-NEXT:  {r1}     %10 = LoadStackInst (:any) {r1} %2: any
// CHECK-NEXT:  {r0}     %11 = ReturnInst {r1} %10: any
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [v1: any, foo: any]

// CHECK:scope %VS1 []

// CHECK:function ""(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = EvalCompilationDataInst empty: any, undefined: undefined, empty: any, empty: any, empty: any, empty: any, %VS0: any, %VS1: any
// CHECK-NEXT:  {r2}      %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  {r2}      %2 = CreateScopeInst (:environment) %VS0: any, {r2} %1: environment
// CHECK-NEXT:  {r1}      %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %4 = StoreFrameInst {r2} %2: environment, {r1} %3: undefined, [%VS0.v1]: any
// CHECK-NEXT:  {r1}      %5 = CreateFunctionInst (:untypedFunction) {r2} %2: environment, %VS0: any, %foo(): functionCode(untyped)
// CHECK-NEXT:  {r0}      %6 = StoreFrameInst {r2} %2: environment, {r1} %5: untypedFunction, [%VS0.foo]: any
// CHECK-NEXT:  {r1}      %7 = LIRLoadConstInst (:uint31) 0: uint31
// CHECK-NEXT:  {r0}      %8 = StoreFrameInst {r2} %2: environment, {r1} %7: uint31, [%VS0.v1]: any
// CHECK-NEXT:  {r1}      %9 = LoadFrameInst (:any) {r2} %2: environment, [%VS0.foo]: any
// CHECK-NEXT:  {r3}     %10 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r4}     %11 = ImplicitMovInst (:undefined) {r3} %10: undefined
// CHECK-NEXT:  {r0}     %12 = HBCCallNInst (:any) {r1} %9: any, empty: any, false: boolean, empty: any, undefined: undefined, {r3} %10: undefined
// CHECK-NEXT:  {r1}     %13 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}     %14 = ReturnInst {r1} %13: undefined
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [v2: any]

// CHECK:scope %VS1 [v1: any, foo: any]

// CHECK:scope %VS2 []

// CHECK:scope %VS3 [B: any, v3: any]

// CHECK:scope %VS4 [B: any, ?B.prototype: object, ?B: object]

// CHECK:function foo(): any
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = EvalCompilationDataInst empty: any, undefined: undefined, empty: any, empty: any, empty: any, empty: any, %VS0: any, %VS1: any, %VS2: any, %VS3: any, %VS4: any
// CHECK-NEXT:  {r6}      %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  {r2}      %2 = CreateScopeInst (:environment) %VS0: any, {r6} %1: environment
// CHECK-NEXT:  {r5}      %3 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}      %4 = StoreFrameInst {r2} %2: environment, {r5} %3: undefined, [%VS0.v2]: any
// CHECK-NEXT:  {r5}      %5 = LIRLoadConstInst (:uint31) 12: uint31
// CHECK-NEXT:  {r0}      %6 = StoreFrameInst {r2} %2: environment, {r5} %5: uint31, [%VS0.v2]: any
// CHECK-NEXT:  {r5}      %7 = LIRLoadConstInst (:boolean) true: boolean
// CHECK-NEXT:  {r0}      %8 = CondBranchInst {r5} %7: boolean, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  {r5}      %9 = CreateScopeInst (:environment) %VS3: any, {r2} %2: environment
// CHECK-NEXT:  {r4}     %10 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}     %11 = StoreFrameInst {r5} %9: environment, {r4} %10: undefined, [%VS3.B]: any
// CHECK-NEXT:  {r4}     %12 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}     %13 = StoreFrameInst {r5} %9: environment, {r4} %12: undefined, [%VS3.v3]: any
// CHECK-NEXT:  {r4}     %14 = CreateScopeInst (:environment) %VS4: any, {r5} %9: environment
// CHECK-NEXT:  {r3}     %15 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}     %16 = StoreFrameInst {r4} %14: environment, {r3} %15: undefined, [%VS4.B]: any
// CHECK-NEXT:  {r3}     %17 = AllocStackInst (:object) $?anon_0_clsPrototype: any
// CHECK-NEXT:  {r1}     %18 = CreateClassInst (:untypedFunction) {r4} %14: environment, %VS4: any, %B(): functionCode(untyped), empty: any, {r3} %17: object
// CHECK-NEXT:  {r3}     %19 = LoadStackInst (:object) {r3} %17: object
// CHECK-NEXT:  {r0}     %20 = StoreFrameInst {r4} %14: environment, {r1} %18: untypedFunction, [%VS4.B]: any
// CHECK-NEXT:  {r0}     %21 = StoreFrameInst {r4} %14: environment, {r1} %18: untypedFunction, [%VS4.?B]: object
// CHECK-NEXT:  {r0}     %22 = StoreFrameInst {r4} %14: environment, {r3} %19: object, [%VS4.?B.prototype]: object
// CHECK-NEXT:  {r0}     %23 = StoreFrameInst {r5} %9: environment, {r1} %18: untypedFunction, [%VS3.B]: any
// CHECK-NEXT:  {r1}     %24 = LIRLoadConstInst (:uint31) 42: uint31
// CHECK-NEXT:  {r0}     %25 = StoreFrameInst {r5} %9: environment, {r1} %24: uint31, [%VS3.v3]: any
// CHECK-NEXT:  {r1}     %26 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r1}     %27 = TryLoadGlobalPropertyInst (:any) {r1} %26: object, "print": string
// CHECK-NEXT:  {r4}     %28 = LoadFrameInst (:any) {r5} %9: environment, [%VS3.v3]: any
// CHECK-NEXT:  {r3}     %29 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r8}     %30 = ImplicitMovInst (:undefined) {r3} %29: undefined
// CHECK-NEXT:  {r7}     %31 = ImplicitMovInst (:any) {r4} %28: any
// CHECK-NEXT:  {r0}     %32 = HBCCallNInst (:any) {r1} %27: any, empty: any, false: boolean, empty: any, undefined: undefined, {r3} %29: undefined, {r4} %28: any
// CHECK-NEXT:  {r1}     %33 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r1}     %34 = TryLoadGlobalPropertyInst (:any) {r1} %33: object, "print": string
// CHECK-NEXT:  {r3}     %35 = LoadFrameInst (:any) {r2} %2: environment, [%VS0.v2]: any
// CHECK-NEXT:  {r4}     %36 = LIRLoadConstInst (:uint31) 10: uint31
// CHECK-NEXT:  {r3}     %37 = BinaryAddInst (:any) {r3} %35: any, {r4} %36: uint31
// CHECK-NEXT:  {r4}     %38 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r8}     %39 = ImplicitMovInst (:undefined) {r4} %38: undefined
// CHECK-NEXT:  {r7}     %40 = ImplicitMovInst (:any) {r3} %37: any
// CHECK-NEXT:  {r0}     %41 = HBCCallNInst (:any) {r1} %34: any, empty: any, false: boolean, empty: any, undefined: undefined, {r4} %38: undefined, {r3} %37: any
// CHECK-NEXT:  {r1}     %42 = LIRGetGlobalObjectInst (:object)
// CHECK-NEXT:  {r1}     %43 = TryLoadGlobalPropertyInst (:any) {r1} %42: object, "print": string
// CHECK-NEXT:  {r4}     %44 = LoadFrameInst (:any) {r6} %1: environment, [%VS1.v1]: any
// CHECK-NEXT:  {r3}     %45 = LIRLoadConstInst (:uint31) 20: uint31
// CHECK-NEXT:  {r4}     %46 = BinaryAddInst (:any) {r4} %44: any, {r3} %45: uint31
// CHECK-NEXT:  {r3}     %47 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r8}     %48 = ImplicitMovInst (:undefined) {r3} %47: undefined
// CHECK-NEXT:  {r7}     %49 = ImplicitMovInst (:any) {r4} %46: any
// CHECK-NEXT:  {r0}     %50 = HBCCallNInst (:any) {r1} %43: any, empty: any, false: boolean, empty: any, undefined: undefined, {r3} %47: undefined, {r4} %46: any
// CHECK-NEXT:  {r0}     %51 = BranchInst %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  {r1}     %52 = LIRLoadConstInst (:undefined) undefined: undefined
// CHECK-NEXT:  {r0}     %53 = ReturnInst {r1} %52: undefined
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  {r1}     %54 = LIRLoadConstInst (:boolean) true: boolean
// CHECK-NEXT:  {r0}     %55 = CondBranchInst {r1} %54: boolean, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [this: object]

// CHECK:scope %VS1 [B: any, ?B.prototype: object, ?B: object]

// CHECK:scope %VS2 [B: any, v3: any]

// CHECK:scope %VS3 [v2: any]

// CHECK:scope %VS4 [v1: any, foo: any]

// CHECK:scope %VS5 []

// CHECK:base constructor B(): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  {r0}      %0 = EvalCompilationDataInst [%VS0.this]: object, undefined: undefined, empty: any, empty: any, [%VS1.?B]: object, empty: any, %VS0: any, %VS1: any, %VS2: any, %VS3: any, %VS4: any, %VS5: any
// CHECK-NEXT:  {r2}      %1 = GetParentScopeInst (:environment) %VS1: any, %parentScope: environment
// CHECK-NEXT:  {r2}      %2 = CreateScopeInst (:environment) %VS0: any, {r2} %1: environment
// CHECK-NEXT:  {r1}      %3 = GetNewTargetInst (:object) %new.target: object
// CHECK-NEXT:  {r1}      %4 = LoadPropertyInst (:any) {r1} %3: object, "prototype": string
// CHECK-NEXT:  {r1}      %5 = LIRAllocObjectFromBufferInst (:object) {r1} %4: any
// CHECK-NEXT:  {r0}      %6 = StoreFrameInst {r2} %2: environment, {r1} %5: object, [%VS0.this]: object
// CHECK-NEXT:  {r1}      %7 = LoadFrameInst (:object) {r2} %2: environment, [%VS0.this]: object
// CHECK-NEXT:  {r0}      %8 = ReturnInst {r1} %7: object
// CHECK-NEXT:function_end
