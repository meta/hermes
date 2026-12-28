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

// Stores with no ImplicitCheckedCast (for-of and destructuring targets: tuple,
// array, object, indexer, nested pattern and member) of a function into a
// slot with a different arity or a rest parameter dropped.
// Flow accepts these flows only with a checked cast (DS2), so each store gets
// the CheckedTypeCastInst an assignment gets: the declaration of h, first,
// for reference.

(function main() {

function f1(x: number): number {
  return x + 1;
}
function r(...xs: number[]): number {
  return xs.length;
}
class C {
  h: (x: number, y: number) => number;
  constructor() {
    this.h = f1;
  }
}
const arr: ((x: number) => number)[] = [f1];
const t: [(x: number) => number] = [f1];
const o: {a: (x: number) => number} = {a: f1};
const d: {[string]: (x: number) => number} = {a: f1};
const tt: [[(x: number) => number]] = [[f1]];
const rs: ((...xs: number[]) => number)[] = [r];
const c: C = new C();
let h: (x: number, y: number) => number = arr[0];

for (const g: (x: number, y: number) => number of arr) print(g(1, 2));
// CHECK: 2
for (h of arr) print(h(1, 2));
// CHECK-NEXT: 2
[h] = t;
print(h(1, 2));
// CHECK-NEXT: 2
[h] = arr;
print(h(1, 2));
// CHECK-NEXT: 2
({a: h} = o);
print(h(1, 2));
// CHECK-NEXT: 2
({a: h} = d);
print(h(1, 2));
// CHECK-NEXT: 2
[[h]] = tt;
print(h(1, 2));
// CHECK-NEXT: 2
[c.h] = t;
print(c.h(1, 2));
// CHECK-NEXT: 2
for (const g: (x: number) => number of rs) print(g(1));
// CHECK-NEXT: 1

})();

// IR-LABEL: function main(
// IR: [[DECL:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[DECL]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[FOROFDECL:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[FOROFDECL]]: function((number, number) => number), [%VS{{[0-9]+}}.g]: uninit|function((number, number) => number)
// IR: [[FOROF:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[FOROF]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[TUPLE:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[TUPLE]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[ARRAY:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[ARRAY]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[OBJECT:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[OBJECT]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[INDEXER:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[INDEXER]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[NESTED:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[NESTED]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[MEMBER:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: PrStoreInst [[MEMBER]]: function((number, number) => number), %{{[0-9]+}}: classInstance(C), 0: uint31, "h": string, false: boolean
// IR: [[REST:%[0-9]+]] = CheckedTypeCastInst (:function((number) => number)) %{{[0-9]+}}: function((...array(number)) => number), type(function((number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[REST]]: function((number) => number), [%VS{{[0-9]+}}.g#1]: uninit|function((number) => number)
