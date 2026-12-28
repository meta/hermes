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

// The value of a class expression in a typed file is typed classConstructor(C),
// from the class expression's Flow type, at -O0 and through TypeInference at -O,
// also if the class has no explicit constructor.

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
// IR:  %{{[0-9]+}} = CreateFunctionInst (:classConstructor()) {{.*}}, %"L 1#"(): functionCode(untyped)

// CHECK: 7
