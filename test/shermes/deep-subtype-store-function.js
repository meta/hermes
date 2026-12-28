/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir %s | %FileCheck --check-prefix=IR %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A (x: number) => number closure stored into (x: number) => mixed slots: a
// static field and a captured variable, so each store is a StoreFrameInst.
// The closure's type is a subtype of the slot's (DS5: the return type is
// covariant), so the stores need no narrow.

(function main() {

function f(x: number): number { return x + 1; }
class S {
  static slot: (x: number) => mixed = f;
}
let g: (x: number) => mixed = f;
function use(): mixed {
  return g(1);
}

S.slot = f;
g = f;
print(S.slot(1), use());
// CHECK: 2 2

})();

// IR-LABEL: function main(
// IR: [[F1:%[0-9]+]] = LoadFrameInst (:function((number) => number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.f]: function((number) => number)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[F1]]: function((number) => number), [%VS{{[0-9]+}}.g]: uninit|function((number) => any)
// IR: [[F2:%[0-9]+]] = LoadFrameInst (:function((number) => number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.f]: function((number) => number)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[F2]]: function((number) => number), [%VS{{[0-9]+}}.slot]: uninit|function((number) => any)
// IR: [[F3:%[0-9]+]] = LoadFrameInst (:function((number) => number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.f]: function((number) => number)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[F3]]: function((number) => number), [%VS{{[0-9]+}}.g]: uninit|function((number) => any)
// IR-LABEL: function <static_elements_initializer:S>(
// IR: [[F4:%[0-9]+]] = LoadFrameInst (:function((number) => number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.f]: function((number) => number)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[F4]]: function((number) => number), [%VS{{[0-9]+}}.slot]: uninit|function((number) => any)
