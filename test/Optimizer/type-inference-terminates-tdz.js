/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xenable-tdz -O -Xdump-functions=f -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Type inference must end on this loop. lit has no portable time limit, so a
// regression shows as a hang.
//
// At first only the initial `empty` has reached `x`, and no value passes the TDZ
// check of `x`. If the type of the check is wider then than at the end of the
// inference, and the types of phis can shrink, the wider type moves between `a`,
// `b` and `c` forever.

(function main() {
  var w = globalThis.q | 0;
  function set() { w = 2; }
  function f(p) {
    var a, b, c;
    while (p()) {
      var t = a;
      a = -b;
      b = -c;
      c = -t;
      if (p()) a = x;
    }
    return [a, b, c];
  }
  globalThis.x = [set, f];
  let x = w;
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:scope %VS0 [w: undefined|number, x: empty|undefined|number]

// CHECK:function f(p: any): object
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %2 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %2: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:undefined|number) undefined: undefined, %BB0, %9: number, %BB3
// CHECK-NEXT:  %5 = PhiInst (:undefined|number) undefined: undefined, %BB0, %8: number, %BB3
// CHECK-NEXT:  %6 = PhiInst (:undefined|number) undefined: undefined, %BB0, %20: undefined|number, %BB3
// CHECK-NEXT:  %7 = UnaryMinusInst (:number) %5: undefined|number
// CHECK-NEXT:  %8 = UnaryMinusInst (:number) %4: undefined|number
// CHECK-NEXT:  %9 = UnaryMinusInst (:number) %6: undefined|number
// CHECK-NEXT:  %10 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        CondBranchInst %10: any, %BB4, %BB3
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %12 = PhiInst (:undefined|number) undefined: undefined, %BB0, %9: number, %BB3
// CHECK-NEXT:  %13 = PhiInst (:undefined|number) undefined: undefined, %BB0, %8: number, %BB3
// CHECK-NEXT:  %14 = PhiInst (:undefined|number) undefined: undefined, %BB0, %20: undefined|number, %BB3
// CHECK-NEXT:  %15 = AllocArrayInst (:object) 3: number
// CHECK-NEXT:        DefineOwnInDenseArrayInst %14: undefined|number, %15: object, 0: number
// CHECK-NEXT:        DefineOwnInDenseArrayInst %13: undefined|number, %15: object, 1: number
// CHECK-NEXT:        DefineOwnInDenseArrayInst %12: undefined|number, %15: object, 2: number
// CHECK-NEXT:        ReturnInst %15: object
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %20 = PhiInst (:undefined|number) %24: undefined|number, %BB4, %7: number, %BB1
// CHECK-NEXT:  %21 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        CondBranchInst %21: any, %BB1, %BB2
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %23 = LoadFrameInst (:empty|undefined|number) %0: environment, [%VS0.x]: empty|undefined|number
// CHECK-NEXT:  %24 = ThrowIfInst (:undefined|number) %23: empty|undefined|number, type(empty)
// CHECK-NEXT:        BranchInst %BB3
// CHECK-NEXT:function_end
