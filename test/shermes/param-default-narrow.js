/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir -Xdump-functions=k %s | %FileCheck --check-prefix=IR %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A typed parameter with a default. Its value is undefined|number (callers
// may omit it); the default replaces undefined, so the value is narrowed by
// undefined on the other edge, the merged value is number, and the store
// into the parameter's variable needs no cast. The parameter is trusted like
// a parameter without a default.

(function main() {

function k(x: number = 1): number {
  return x + 1;
}

print(k(), k(2));
// CHECK: 2 3

})();

// IR-LABEL: function k(
// IR: [[PARAM:%[0-9]+]] = LoadParamInst (:undefined|number) %x: undefined|number
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:number) [[PARAM]]: undefined|number
// IR: [[P:%[0-9]+]] = PhiInst (:number) [[N]]: number, %BB{{[0-9]+}}, 1: uint31, %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: number, [%VS{{[0-9]+}}.x]: number
