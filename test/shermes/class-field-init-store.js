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

// An object of type {x: number} stored into {+x: number | string} slots by a
// static field initializer, an instance field initializer and a variable
// declaration. Field initializers are checked against the field's declared
// type like other stores. The value's type is a subtype of the slot's (DS6),
// so each store takes the value directly.

(function main() {

const o: {x: number} = {x: 1};
class S {
  static slot: {+x: number | string} = o;
  field: {+x: number | string} = o;
}
let t: {+x: number | string} = o;
function use(): number | string {
  return t.x;
}

print(S.slot.x, new S().field.x, use());
// CHECK: 1 1 1

})();

// IR-LABEL: function main(
// IR: [[T:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[T]]: exactObject(x: number), [%VS{{[0-9]+}}.t]: uninit|exactObject(+x: string|number)
// IR-LABEL: function <instance_members_initializer:S>(
// IR: [[F:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NEXT: PrStoreInst [[F]]: exactObject(x: number), %{{[0-9]+}}: classInstance(S), 0: uint31, "field": string, false: boolean
// IR-LABEL: function <static_elements_initializer:S>(
// IR: [[S:%[0-9]+]] = ThrowIfInst (:exactObject(x: number)) %{{[0-9]+}}: uninit|exactObject(x: number), type(uninit)
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[S]]: exactObject(x: number), [%VS{{[0-9]+}}.slot]: uninit|exactObject(+x: string|number)
