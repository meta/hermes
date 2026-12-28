/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -Xdump-functions=castUnion,castClosure,castNumber -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Type inference must end on these loops. lit has no portable time limit, so a
// regression shows as a hang.
//
// The variables of each loop feed each other. If an instruction in the loop has
// a wider type early in the inference than at its end, and the types of phis can
// shrink, the wider type moves from variable to variable forever. If they only
// grow, it stays in the phis, and the types below are wider than they should be.

(function main() {
  // `b` starts as `undefined`, which the cast to `number | string` rejects. The
  // type of that cast is `string` in the end. It must not be its declared type
  // before that.
  function castUnion(p: any): any {
    let a: any = undefined, b: any = undefined, c: any = undefined;
    while (p()) {
      a = (c: number | string | void);
      c = "s";
      if (p()) c = (b: number | string);
      b = (a: number | string | void);
    }
    return a;
  }

  type T = (() => void) | {x: number} | void;

  // No cast fails here. The type of the closure is a function in the end. It must
  // not be `object`, the type that every closure has, before that.
  function castClosure(p: any): any {
    let a: any = undefined, b: any = undefined, c: any = undefined;
    while (p()) {
      a = (c: T);
      c = (b: T);
      if (p()) c = function (): void {};
      b = (a: T);
    }
    return a;
  }

  // As castUnion. The type of the cast is `uint31` in the end, that of the
  // literal, and must not be its declared type, `number`, before that.
  function castNumber(p: any): any {
    let a: any = undefined, b: any = undefined, c: any = undefined;
    while (p()) {
      a = (c: number | void);
      c = 1;
      if (p()) c = (b: number);
      b = (a: number | void);
    }
    return a;
  }

  globalThis.x = [castUnion, castClosure, castNumber];
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:function castUnion(p: any): undefined|string [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %1: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = PhiInst (:undefined|string) undefined: undefined, %BB0, %11: string, %BB4
// CHECK-NEXT:  %4 = PhiInst (:undefined|string) undefined: undefined, %BB0, %3: undefined|string, %BB4
// CHECK-NEXT:  %5 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %7 = PhiInst (:undefined|string) undefined: undefined, %BB0, %3: undefined|string, %BB4
// CHECK-NEXT:       ReturnInst %7: undefined|string
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %9 = CheckedTypeCastInst (:string) %4: undefined|string, type(string|number)
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %11 = PhiInst (:string) %9: string, %BB3, "s": string, %BB1
// CHECK-NEXT:  %12 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        CondBranchInst %12: any, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function castClosure(p: any): undefined|function(() => undefined) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %1: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = PhiInst (:undefined|function(() => undefined)) undefined: undefined, %BB0, %11: undefined|function(() => undefined), %BB4
// CHECK-NEXT:  %4 = PhiInst (:undefined|function(() => undefined)) undefined: undefined, %BB0, %3: undefined|function(() => undefined), %BB4
// CHECK-NEXT:  %5 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %7 = PhiInst (:undefined|function(() => undefined)) undefined: undefined, %BB0, %3: undefined|function(() => undefined), %BB4
// CHECK-NEXT:       ReturnInst %7: undefined|function(() => undefined)
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %9 = CreateFunctionInst (:function(() => undefined)) empty: any, empty: any, %c(): functionCode(() => undefined)
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %11 = PhiInst (:undefined|function(() => undefined)) %9: function(() => undefined), %BB3, %4: undefined|function(() => undefined), %BB1
// CHECK-NEXT:  %12 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        CondBranchInst %12: any, %BB1, %BB2
// CHECK-NEXT:function_end

// CHECK:function castNumber(p: any): undefined|uint31 [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %1: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = PhiInst (:undefined|uint31) undefined: undefined, %BB0, %11: uint31, %BB4
// CHECK-NEXT:  %4 = PhiInst (:undefined|uint31) undefined: undefined, %BB0, %3: undefined|uint31, %BB4
// CHECK-NEXT:  %5 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB3, %BB4
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %7 = PhiInst (:undefined|uint31) undefined: undefined, %BB0, %3: undefined|uint31, %BB4
// CHECK-NEXT:       ReturnInst %7: undefined|uint31
// CHECK-NEXT:%BB3:
// CHECK-NEXT:  %9 = CheckedTypeCastInst (:uint31) %4: undefined|uint31, type(number)
// CHECK-NEXT:        BranchInst %BB4
// CHECK-NEXT:%BB4:
// CHECK-NEXT:  %11 = PhiInst (:uint31) %9: uint31, %BB3, 1: uint31, %BB1
// CHECK-NEXT:  %12 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:        CondBranchInst %12: any, %BB1, %BB2
// CHECK-NEXT:function_end
