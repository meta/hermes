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

// A class expression in a typed file without an explicit constructor is
// lowered as a legacy class, whose implicit constructor has untyped code. Its
// CreateClassInst is typed classConstructor(C) all the same, from the class
// expression's Flow type, at -O0 and through TypeInference at -O.

function main(): void {
  'noinline';
  const L: any = class {
    m(): number {
      return 7;
    }
  };
  print(new L().m());
}
main();

// IR-LABEL:function main(): undefined {{.*}}
// IR:  %{{[0-9]+}} = CreateClassInst (:classConstructor()) {{.*}}, %L(): functionCode(untyped), {{.*}}

// CHECK: 7
