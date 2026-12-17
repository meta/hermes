/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 "-Xdump-functions=g,g 1#" -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s

// A typed generator nested in a method of a typed class, without a `this`
// annotation: its outer and inner functions both take `this` as any, which
// LowerGeneratorFunction requires to match. It is called with an undefined
// `this`.

class C {
  m(): number {
    function* g(x: number): number {
      yield x + (this === undefined ? 0 : 100);
      return x + 1;
    }
    const it: any = g(3);
    return it.next().value + it.next().value;
  }
}
print(new C().m());
// CHECK: 7

// IR-LABEL: generator inner "g 1#"(x: number): any [typed]
// IR: {{%[0-9]+}} = LoadParamInst (:any) %<this>: any
