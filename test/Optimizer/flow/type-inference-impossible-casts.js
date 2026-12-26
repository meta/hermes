/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -Xdump-functions=emptyIntersection,onItself,onEachOther,returnsCast -dump-ir %s | %FileCheckOrRegen --match-full-lines %s

// Casts that can never succeed get a type all the same: no instruction with an
// output may end type inference as `notype`.

(function main() {
  // `a` is `undefined`, so the first cast cannot succeed, and the type of the
  // second one is inferred as `number`. Then the optimizer makes `undefined`
  // the operand of the second cast too. Its declared type allows that, but the
  // type it already had does not.
  function emptyIntersection(p: any): any {
    let a: any = undefined, b: any = undefined;
    while (p()) {
      b = (a: number | string);
      b = (b: number | void);
    }
    return a;
  }

  // The cast depends on its own result.
  function onItself(p: any): any {
    let a: any = undefined;
    while (p()) {
      a = (a: number | string);
    }
    return a;
  }

  // Each cast depends on the result of the other.
  function onEachOther(p: any): any {
    let a: any = undefined, b: any = null;
    while (p()) {
      a = (b: number);
      b = (a: string);
    }
    return [a, b];
  }

  // The only value that this function returns is the result of the cast. That
  // does not make it a function that never returns.
  function returnsCast(): string {
    var one: any = 1;
    return (one: string);
  }

  globalThis.x = [emptyIntersection, onItself, onEachOther, returnsCast];
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:function emptyIntersection(p: any): undefined [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %1: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = CheckedTypeCastInst (:string|number) undefined: undefined, type(string|number)
// CHECK-NEXT:  %4 = CheckedTypeCastInst (:number) undefined: undefined, type(undefined|number)
// CHECK-NEXT:  %5 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:       ReturnInst undefined: undefined
// CHECK-NEXT:function_end

// CHECK:function onItself(p: any): undefined|string|number [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %1 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %1: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %3 = PhiInst (:undefined|string|number) undefined: undefined, %BB0, %4: string|number, %BB1
// CHECK-NEXT:  %4 = CheckedTypeCastInst (:string|number) %3: undefined|string|number, type(string|number)
// CHECK-NEXT:  %5 = CallInst (:any) %0: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %5: any, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %7 = PhiInst (:undefined|string|number) undefined: undefined, %BB0, %4: string|number, %BB1
// CHECK-NEXT:       ReturnInst %7: undefined|string|number
// CHECK-NEXT:function_end

// CHECK:scope %VS0 [?Array.prototype: classInstance()]

// CHECK:function onEachOther(p: any): array(any) [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = GetParentScopeInst (:environment) %VS0: any, %parentScope: environment
// CHECK-NEXT:  %1 = LoadParamInst (:any) %p: any
// CHECK-NEXT:  %2 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %2: any, %BB1, %BB2
// CHECK-NEXT:%BB1:
// CHECK-NEXT:  %4 = PhiInst (:null|string) null: null, %BB0, %6: string, %BB1
// CHECK-NEXT:  %5 = CheckedTypeCastInst (:number) %4: null|string, type(number)
// CHECK-NEXT:  %6 = CheckedTypeCastInst (:string) %5: number, type(string)
// CHECK-NEXT:  %7 = CallInst (:any) %1: any, empty: any, false: boolean, empty: any, undefined: undefined, undefined: undefined
// CHECK-NEXT:       CondBranchInst %7: any, %BB1, %BB2
// CHECK-NEXT:%BB2:
// CHECK-NEXT:  %9 = PhiInst (:null|string) null: null, %BB0, %6: string, %BB1
// CHECK-NEXT:  %10 = PhiInst (:undefined|number) undefined: undefined, %BB0, %5: number, %BB1
// CHECK-NEXT:  %11 = LoadFrameInst (:classInstance()) %0: environment, [%VS0.?Array.prototype]: classInstance()
// CHECK-NEXT:  %12 = AllocFastArrayInst (:object) 2: number, %11: classInstance()
// CHECK-NEXT:  %13 = UnionNarrowTrustedInst (:array(any)) %12: object
// CHECK-NEXT:        FastArrayPushInst %10: undefined|number, %13: array(any)
// CHECK-NEXT:        FastArrayPushInst %9: null|string, %13: array(any)
// CHECK-NEXT:        ReturnInst %13: array(any)
// CHECK-NEXT:function_end

// CHECK:function returnsCast(): string [typed]
// CHECK-NEXT:%BB0:
// CHECK-NEXT:  %0 = CheckedTypeCastInst (:string) 1: number, type(string)
// CHECK-NEXT:       ReturnInst %0: string
// CHECK-NEXT:function_end
