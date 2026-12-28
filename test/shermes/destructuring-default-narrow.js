/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir -Xdump-functions=indexerNumber,indexerClass,indexerFunction,fieldVoid,member,forOfPattern %s | %FileCheck --check-prefix=IR %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O0 -verify-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// Destructuring defaults whose source may be undefined (an indexer's value
// or a `T | void` field), stored into a wider target that excludes
// undefined: the source flows into the target without a cast. The default
// is taken when the source is undefined, so the value merged with it is
// narrowed by undefined on the other edge, and the merged value is stored
// directly. Targets: identifiers, a member, and a for-of pattern. Each store
// is in its own function, so that its IR checks are anchored by a label.

(function main() {

class Base {
  constructor() {}
}
class D1 extends Base {
  constructor() {
    super();
  }
}
class C {
  u: number | string;
  constructor() {
    this.u = "s";
  }
}
function f1(x: number): number {
  return x + 1;
}
const dn: {[string]: number} = {a: 1};
const dd: {[string]: D1} = {a: new D1()};
const df: {[string]: (x: number) => number} = {a: f1};
const ds: {[string]: number}[] = [{a: 2}];
const o: {a: D1 | void} = {a: undefined};
const c: C = new C();
let x: number | string = "s";
let b: Base = new Base();
let h: ((x: number) => number) | string = "s";

function indexerNumber(): void {
  ({a: x = 0} = dn);
}
function indexerClass(): void {
  ({a: b = new D1()} = dd);
}
function indexerFunction(): void {
  ({a: h = f1} = df);
}
function fieldVoid(): void {
  ({a: b = new D1()} = o);
}
function member(): void {
  ({a: c.u = 0} = dn);
}
function forOfPattern(): void {
  for ({a: x = 0} of ds) print(x);
}

indexerNumber();
print(x);
// CHECK: 1
indexerClass();
print(b instanceof D1);
// CHECK-NEXT: true
indexerFunction();
print(typeof h);
// CHECK-NEXT: function
fieldVoid();
print(b instanceof D1);
// CHECK-NEXT: true
member();
print(c.u);
// CHECK-NEXT: 1
forOfPattern();
// CHECK-NEXT: 2

})();

// IR-LABEL: function indexerNumber(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: undefined|number
// IR: [[P:%[0-9]+]] = PhiInst (:number) [[N]]: number, %BB{{[0-9]+}}, 0: uint31, %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: number, [%VS{{[0-9]+}}.x]: string|number

// IR-LABEL: function indexerClass(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:classInstance(D1)) %{{[0-9]+}}: undefined|classInstance(D1)
// IR: [[P:%[0-9]+]] = PhiInst (:classInstance(D1)) [[N]]: classInstance(D1), %BB{{[0-9]+}}, %{{[0-9]+}}: classInstance(D1), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: classInstance(D1), [%VS{{[0-9]+}}.b]: uninit|classInstance(Base)

// IR-LABEL: function indexerFunction(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:function((number) => number)) %{{[0-9]+}}: undefined|function((number) => number)
// IR: [[P:%[0-9]+]] = PhiInst (:function((number) => number)) [[N]]: function((number) => number), %BB{{[0-9]+}}, %{{[0-9]+}}: function((number) => number), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: function((number) => number), [%VS{{[0-9]+}}.h]: string|function((number) => number)

// IR-LABEL: function fieldVoid(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:classInstance(D1)) %{{[0-9]+}}: undefined|classInstance(D1)
// IR: [[P:%[0-9]+]] = PhiInst (:classInstance(D1)) [[N]]: classInstance(D1), %BB{{[0-9]+}}, %{{[0-9]+}}: classInstance(D1), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: classInstance(D1), [%VS{{[0-9]+}}.b]: uninit|classInstance(Base)

// IR-LABEL: function member(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: undefined|number
// IR: [[P:%[0-9]+]] = PhiInst (:number) [[N]]: number, %BB{{[0-9]+}}, 0: uint31, %BB{{[0-9]+}}
// IR-NEXT: PrStoreInst [[P]]: number, %{{[0-9]+}}: classInstance(C), 0: uint31, "u": string, false: boolean

// IR-LABEL: function forOfPattern(
// IR: [[N:%[0-9]+]] = UnionNarrowTrustedInst (:number) %{{[0-9]+}}: undefined|number
// IR: [[P:%[0-9]+]] = PhiInst (:number) [[N]]: number, %BB{{[0-9]+}}, 0: uint31, %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[P]]: number, [%VS{{[0-9]+}}.x]: string|number
