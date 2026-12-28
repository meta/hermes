/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -verify-ir -Xdump-functions=main -dump-ir %s | %FileCheck %s

// The value of a class expression is the result of the builtin functionToClass.
// The optimizer knows which function that is and the value of 'prototype', so it
// inlines `new C(i)`, does not load 'prototype', and removes the instances.

function main(n: number): any {
  'noinline';
  const C: any = class {
    x: any;
    constructor(x: any) {
      this.x = x;
    }
  };
  let last: any;
  for (let i: number = 0; i < n; ++i) {
    last = new C(i).x;
  }
  return last;
}

print(main(3));

// CHECK-LABEL:function main(
// CHECK:CallBuiltinInst (:classConstructor()) [HermesBuiltin.functionToClass]
// CHECK-NOT:LoadPropertyInst
// CHECK-NOT:CallInst
// CHECK-NOT:AllocTypedObjectInst
// CHECK-LABEL:function_end
