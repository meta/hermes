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

// An object of type {x: number} stored into {+x: mixed} slots: a static field
// and a captured variable, so each store is a StoreFrameInst. Its type is a
// subtype of the slot's (DS6: an invariant field flows into a read-only one,
// which is covariant), so the stores need no narrow.

(function main() {

const o: {x: number} = {x: 1};
class S {
  static slot: {+x: mixed} = o;
}
let g: {+x: mixed} = o;
function use(): mixed {
  return g.x;
}

S.slot = o;
g = o;
print(S.slot.x, use());
// CHECK: 1 1

})();

// IR-LABEL: function main(
// IR: [[O1:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[O1]]: exactObject(x: number), [%VS{{[0-9]+}}.g]: uninit|exactObject(+x: any)
// IR: [[O2:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[O2]]: exactObject(x: number), [%VS{{[0-9]+}}.slot]: uninit|exactObject(+x: any)
// IR: [[O3:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[O3]]: exactObject(x: number), [%VS{{[0-9]+}}.g]: uninit|exactObject(+x: any)
// IR-LABEL: function <static_elements_initializer:S>(
// IR: [[O4:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NOT: UnionNarrowTrustedInst
// IR: StoreFrameInst %{{[0-9]+}}: environment, [[O4]]: exactObject(x: number), [%VS{{[0-9]+}}.slot]: uninit|exactObject(+x: any)
