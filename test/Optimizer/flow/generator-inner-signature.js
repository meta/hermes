/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -Xdump-functions=main,g,d,r,ar -dump-ir %s | %FileCheck --check-prefix=IRGEN %s
// RUN: %shermes -typed -O0 -verify-ir -Xcustom-opt=lowergeneratorfunction -Xdump-functions=main,g,d,r,ar -dump-ir %s | %FileCheck --check-prefix=LOWERED %s

// The inner function of a typed generator or async function is entered with
// the outer function's `this` and arguments, so its signature has them and
// returns any. LowerGeneratorFunction moves the parameters to the outer
// function and replaces the inner signature with (this, action, value),
// which drops the rest parameter. The outer signatures do not change.

'use strict';

function main(): void {
  class C {
    constructor() {}
  }

  function* g(this: C, x: number, y?: string): number {
    yield x;
    return x;
  }

  function* d(x: number = 1, {a}: {a: number}): number {
    yield a;
    return x;
  }

  function* r(x: number, ...xs: number[]): number {
    yield xs.length;
    return x;
  }

  const ar = async (x: number): number => x;
}

// IRGEN-LABEL: function main(): undefined
// IRGEN: %g(): functionCode(generator (this: classInstance(C), number, string=) => object)
// IRGEN: %d(): functionCode(generator (number=, exactObject(a: number)) => object)
// IRGEN: %r(): functionCode(generator (number, ...array(number)) => object)
// IRGEN: %ar(): functionCode(async (number) => object)
// IRGEN-LABEL: function g(): object
// IRGEN: CreateGeneratorInst {{.*}} %"g 1#"(): functionCode((this: classInstance(C), number, string=) => any)
// IRGEN-LABEL: function d(): object
// IRGEN: CreateGeneratorInst {{.*}} %"d 1#"(): functionCode((number=, exactObject(a: number)) => any)
// IRGEN-LABEL: function r(): object
// IRGEN: CreateGeneratorInst {{.*}} %"r 1#"(): functionCode((number, ...array(number)) => any)
// IRGEN-LABEL: function ar(): object
// IRGEN: CreateGeneratorInst {{.*}} %?anon_0_ar(): functionCode((number) => any)

// LOWERED-LABEL: function main(): undefined
// LOWERED: %g(): functionCode(generator (this: classInstance(C), number, string=) => object)
// LOWERED: %d(): functionCode(generator (number=, exactObject(a: number)) => object)
// LOWERED: %r(): functionCode(generator (number, ...array(number)) => object)
// LOWERED: %ar(): functionCode(async (number) => object)
// LOWERED-LABEL: function g(x: number, y: undefined|string): object
// LOWERED: CreateGeneratorInst {{.*}} %"g 1#"(): functionCode((this: classInstance(C), number, any=) => any)
// LOWERED-LABEL: function d(x: undefined|number, {{.*}}: exactObject(a: number)): object
// LOWERED: CreateGeneratorInst {{.*}} %"d 1#"(): functionCode((number, any=) => any)
// LOWERED-LABEL: function r(x: number): object
// LOWERED: CreateGeneratorInst {{.*}} %"r 1#"(): functionCode((number, any=) => any)
// LOWERED-LABEL: function ar(x: number): object
// LOWERED: CreateGeneratorInst {{.*}} %?anon_0_ar(): functionCode((number, any=) => any)
