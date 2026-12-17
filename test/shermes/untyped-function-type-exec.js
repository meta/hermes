/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -verify-ir -Xdump-functions=main -dump-ir %s | %FileCheck --match-full-lines --check-prefix=IR %s
// RUN: %shermes -typed -O0 -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -verify-ir -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A variable of Flow's untyped function type is untypedFunction in the IR. A
// value of type any stored into it is cast to untypedFunction, which the
// backends check as an object.

function main(): void {
  function u() {
    return 1;
  }
  let v = u;
  const a: any = function () {
    return 2;
  };
  v = a;
  print(v());
}
main();

// IR-LABEL:function main(): undefined [typed]
// IR:  %{{[0-9]+}} = CheckedTypeCastInst (:untypedFunction) %{{[0-9]+}}: any, type(untypedFunction)

// CHECK: 2
