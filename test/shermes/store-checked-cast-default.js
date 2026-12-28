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

// Destructuring defaults that Flow accepts only with a checked cast into the
// target. The default gets the cast (an ImplicitCheckedCast, as in a
// declaration pattern), and so does the merged value when the source needs
// one (an arity change). A source that may be undefined is narrowed by
// undefined before the merge, so it needs no cast of its own. Flow does not
// support defaults in typed tuple and array destructuring, so the array
// pattern destructures an untyped value.

(function main() {

function f1(x: number): number {
  return x + 1;
}
function f2(x: number, y: number): number {
  return x + y;
}
const o2: {a: ((x: number, y: number) => number) | void} = {a: undefined};
const os: {a: string | void} = {a: undefined};
const os3: {a: string} = {a: "q"};
const d1: {[string]: (x: number) => number} = {a: f1};
const t2: any = JSON.parse("[]");
let h: (x: number, y: number) => number = f2;
let hs: ((x: number, y: number) => number) | string = "s";

({a: h = f1} = o2);
print(h(1, 2));
// CHECK: 2
({a: hs = f1} = os);
print(typeof hs);
// CHECK-NEXT: function
({a: hs = f1} = os3);
print(typeof hs);
// CHECK-NEXT: string
({a: hs = f1} = d1);
print(typeof hs);
// CHECK-NEXT: function
h = f2;
[h = f1] = t2;
print(h(1, 2));
// CHECK-NEXT: 2

})();

// IR-LABEL: function main(
// IR: [[DEF1:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR: [[PHI1:%[0-9]+]] = PhiInst (:function((number, number) => number)) %{{[0-9]+}}: function((number, number) => number), %BB{{[0-9]+}}, [[DEF1]]: function((number, number) => number), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[PHI1]]: function((number, number) => number), [%VS{{[0-9]+}}.h]: uninit|function((number, number) => number)
// IR: [[DEF2:%[0-9]+]] = CheckedTypeCastInst (:string|function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(string|function((number, number) => number))
// IR: [[PHI2:%[0-9]+]] = PhiInst (:string|function((number, number) => number)) %{{[0-9]+}}: string, %BB{{[0-9]+}}, [[DEF2]]: string|function((number, number) => number), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[PHI2]]: string|function((number, number) => number), [%VS{{[0-9]+}}.hs]: string|function((number, number) => number)
// IR: [[DEF3:%[0-9]+]] = CheckedTypeCastInst (:string|function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(string|function((number, number) => number))
// IR: [[PHI3:%[0-9]+]] = PhiInst (:string|function((number, number) => number)) %{{[0-9]+}}: string, %BB{{[0-9]+}}, [[DEF3]]: string|function((number, number) => number), %BB{{[0-9]+}}
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[PHI3]]: string|function((number, number) => number), [%VS{{[0-9]+}}.hs]: string|function((number, number) => number)
// IR: [[DEF5:%[0-9]+]] = CheckedTypeCastInst (:string|function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(string|function((number, number) => number))
// IR: [[PHI5:%[0-9]+]] = PhiInst (:string|function((number) => number)|function((number, number) => number)) %{{[0-9]+}}: function((number) => number), %BB{{[0-9]+}}, [[DEF5]]: string|function((number, number) => number), %BB{{[0-9]+}}
// IR-NEXT: [[V5:%[0-9]+]] = CheckedTypeCastInst (:string|function((number, number) => number)) [[PHI5]]: string|function((number) => number)|function((number, number) => number), type(string|function((number, number) => number))
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[V5]]: string|function((number, number) => number), [%VS{{[0-9]+}}.hs]: string|function((number, number) => number)
// IR: [[DEF4:%[0-9]+]] = CheckedTypeCastInst (:function((number, number) => number)) %{{[0-9]+}}: function((number) => number), type(function((number, number) => number))
// IR-NEXT: StoreStackInst [[DEF4]]: function((number, number) => number), %{{[0-9]+}}: any
