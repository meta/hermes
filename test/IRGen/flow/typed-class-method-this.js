/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -Werror -typed -O0 -verify-ir -dump-ir %s | %FileCheck --match-full-lines %s

// An untyped method of a typed class takes the class instance as its 'this',
// and an untyped static method takes the class constructor.

class C {
  x: number;
  constructor() {
    this.x = 1;
  }
  u() {
    return this.v();
  }
  v(): number {
    return this.x;
  }
  static s() {
    return this;
  }
}
new C().u();
C.s();

// CHECK-LABEL: function s(): any
// CHECK-NEXT: %BB0:
// CHECK-NEXT:   {{%[0-9]+}} = LoadParamInst (:function((this: classInstance(C)) => undefined)) %<this>: function((this: classInstance(C)) => undefined)
// CHECK-NOT:    UnionNarrowTrustedInst
// CHECK:        function_end

// CHECK-LABEL: function u(): any
// CHECK-NEXT: %BB0:
// CHECK-NEXT:   [[THIS:%[0-9]+]] = LoadParamInst (:classInstance(C)) %<this>: classInstance(C)
// CHECK:        {{%[0-9]+}} = TypedLoadParentInst (:object) [[THIS]]: classInstance(C)
