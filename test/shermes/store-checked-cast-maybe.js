/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir -Xdump-functions=main %s | %FileCheck --check-prefix=IR %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A nullable value of a subtype stored into a supertype slot with no
// ImplicitCheckedCast (for-of and destructuring targets). Flow narrows `?T` to
// T, which flows into the slot, and requires a checked cast for the null and
// undefined arms, so each store gets a CheckedTypeCastInst.

(function main() {

class Base {
  constructor() {}
}
class Derived extends Base {
  constructor() {
    super();
  }
}
const arr: (?Derived)[] = [new Derived()];
const t: [?Derived] = [new Derived()];
const o: {x: number} = {x: 1};
const objs: (?{x: number})[] = [o];
let b: Base = new Base();

for (const d: Base of arr) print(d instanceof Derived);
// CHECK: true
[b] = t;
print(b instanceof Derived);
// CHECK-NEXT: true
for (const p: {+x: number | string} of objs) print(p.x);
// CHECK-NEXT: 1

})();

// IR-LABEL: function main(
// IR: [[FOROF:%[0-9]+]] = CheckedTypeCastInst (:classInstance(Base)) %{{[0-9]+}}: undefined|null|classInstance(Derived), type(classInstance(Base))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[FOROF]]: classInstance(Base), [%VS{{[0-9]+}}.d]: uninit|classInstance(Base)
// IR: [[TUPLE:%[0-9]+]] = CheckedTypeCastInst (:classInstance(Base)) %{{[0-9]+}}: undefined|null|classInstance(Derived), type(classInstance(Base))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[TUPLE]]: classInstance(Base), [%VS{{[0-9]+}}.b]: uninit|classInstance(Base)
// IR: [[OBJ:%[0-9]+]] = CheckedTypeCastInst (:exactObject(+x: string|number)) %{{[0-9]+}}: undefined|null|exactObject(x: number), type(exactObject(+x: string|number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[OBJ]]: exactObject(+x: string|number), [%VS{{[0-9]+}}.p]: uninit|exactObject(+x: string|number)
