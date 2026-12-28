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

// for-of over arrays of tuples and objects with pattern targets: each leaf
// store of a function into a slot of a different arity, an identifier or a
// member, gets the CheckedTypeCastInst that Flow requires (DS2).

(function main() {

function f1(x: number): number {
  return x + 1;
}
class C {
  h: (x: number, y: number) => number;
  constructor() {
    this.h = f1;
  }
}
const tt: [(x: number) => number][] = [[f1]];
const os: {a: (x: number) => number}[] = [{a: f1}];
const c: C = new C();
let h: (x: number, y: number) => number = f1;

for ([h] of tt) print(h(1, 2));
// CHECK: 2
for ({a: h} of os) print(h(1, 2));
// CHECK-NEXT: 2
for ([c.h] of tt) print(c.h(1, 2));
// CHECK-NEXT: 2

})();

// IR-LABEL: function main(
// IR: [[DECL:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[DECL]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[TUPLE:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[TUPLE]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[OBJECT:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[OBJECT]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[MEMBER:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: PrStoreInst [[MEMBER]]: function((number, number) => number), %{{[0-9]+}}: classInstance(C), 0: uint31, "h": string, false: boolean
