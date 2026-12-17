/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -Xdump-functions=main -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O -verify-ir -Xdump-functions=main -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A class expression in a typed file is lowered as a legacy class, with a
// typed constructor. Its CreateClassInst is typed classConstructor(C), from
// the class expression's Flow type, while the constructor's code keeps its
// signature, at -O0 and through TypeInference at -O.

function main(): void {
  'noinline';
  const L: any = class {
    constructor(x: number) {}
    m(): number {
      return 7;
    }
  };
  print(new L(3).m());
}
main();

// IR-LABEL:function main(): undefined {{.*}}
// IR:  %{{[0-9]+}} = CreateClassInst (:classConstructor()) {{.*}}, %L(): functionCode((this: classInstance(), number) => object), {{.*}}

// CHECK: 7
