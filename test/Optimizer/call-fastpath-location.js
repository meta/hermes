/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -target=HBC -dump-ir -dump-source-location=loc %s | %FileCheckOrRegen --match-full-lines %s

// The fast paths of f.call() and f.apply(x, arguments) must have the location
// of the original call.

function foo(f, a, b) {
  return f.call(a, b);
}

function bar(f) {
  return f.apply(this, arguments);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:function global(): undefined
// CHECK-NEXT:source location: [{{.*}}call-fastpath-location.js:13:1 ... {{.*}}call-fastpath-location.js:19:2)
// CHECK-NEXT:%BB0:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:       DeclareGlobalVarInst "foo": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:       DeclareGlobalVarInst "bar": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:  %2 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %foo(): functionCode(untyped)
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:       StorePropertyLooseInst %2: untypedFunction, globalObject: object, "foo": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:  %4 = CreateFunctionInst (:untypedFunction) empty: any, empty: any, %bar(): functionCode(untyped)
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:       StorePropertyLooseInst %4: untypedFunction, globalObject: object, "bar": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:19:1
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function foo(f: any, a: any, b: any): any
// CHECK-NEXT:source location: [{{.*}}call-fastpath-location.js:13:1 ... {{.*}}call-fastpath-location.js:15:2)
// CHECK-NEXT:%BB0:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:  %0 = LoadParamInst (:any) %f: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:  %1 = LoadParamInst (:any) %a: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:13:1
// CHECK-NEXT:  %2 = LoadParamInst (:any) %b: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:  %3 = LoadPropertyInst (:any) %0: any, "call": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:       BranchIfBuiltinInst [HermesBuiltin.functionPrototypeCall]: number, %3: any, %BB2, %BB3
// CHECK-NEXT:%BB1:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:  %5 = PhiInst (:any) %7: any, %BB2, %9: any, %BB3
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:3
// CHECK-NEXT:       ReturnInst %5: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:  %7 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, %1: any, %2: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:       BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:  %9 = CallInst (:any) %3: any, empty: any, false: boolean, empty: any, undefined: undefined, %0: any, %1: any, %2: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:14:16
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:function_end

// CHECK:function bar(f: any): any
// CHECK-NEXT:source location: [{{.*}}call-fastpath-location.js:17:1 ... {{.*}}call-fastpath-location.js:19:2)
// CHECK-NEXT:%BB0:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:17:1
// CHECK-NEXT:  %0 = CreateArgumentsLooseInst (:object)
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:17:1
// CHECK-NEXT:  %1 = LoadParamInst (:any) %<this>: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:17:1
// CHECK-NEXT:  %2 = CoerceThisNSInst (:object) %1: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:17:1
// CHECK-NEXT:  %3 = LoadParamInst (:any) %f: any
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:  %4 = LoadPropertyInst (:any) %3: any, "apply": string
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:       BranchIfBuiltinInst [HermesBuiltin.functionPrototypeApply]: number, %4: any, %BB3, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:  %6 = PhiInst (:any) %10: any, %BB3, %8: any, %BB2
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:3
// CHECK-NEXT:       ReturnInst %6: any
// CHECK-NEXT:%BB2:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:  %8 = CallInst (:any) %4: any, empty: any, false: boolean, empty: any, undefined: undefined, %3: any, %2: object, %0: object
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:       BranchInst %BB1
// CHECK-NEXT:%BB3:
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:  %10 = CallBuiltinInst (:any) [HermesBuiltin.applyArguments]: number, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined, %3: any, %2: object
// CHECK-NEXT:; {{.*}}call-fastpath-location.js:18:17
// CHECK-NEXT:        BranchInst %BB1
// CHECK-NEXT:function_end
