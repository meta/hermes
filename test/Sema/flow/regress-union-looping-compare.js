/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s > %t.out 2>&1; echo "status=$?" >> %t.out
// RUN: %FileCheck %s --input-file=%t.out

// The program of dz 01a28b21-3cee. It has errors (A14 is undefined, and A10
// refers to itself), and Sema used to assert "recursive unions are not
// comparable" before reporting them: it sorted an arm that reaches a union
// with looping arms, and so compared that union. Such an arm reaches a
// cycle now, so it is looping and never compared.

class P0 { f: A21; }
class P1 { f: (number | A14)[]; }
class C0<X> { f: X; }
class C1<X> { f: X; }
class C2<X> { f: X; }
type A0 = {a: A24};
type A1 = ?P0;
type A2 = (?P0) | 2 | (?{}) | [A9 | A25 | 'b', P1];
type A3 = ?(((o?: A4) => A19) | ((a: A6) => A20));
type A4 = [A21, void];
type A6 = ?A25;
type A8 = A18;
type A9 = {};
type A10 = 2 | [A2, C0<A3>, [A11]] | A10 | [?A1];
type A11 = any;
type A12 = {-a: 1[], b: [A23 | A4 | false | A15], c: {-a: C2<any>}};
type A15 = [[A4[]], [any, (o?: A12) => A17]];
type A16 = {};
type A17 = {[k: [true, {[k: number]: false}]]: C2<'b'>};
type A18 = P0;
type A19 = 2;
type A20 = C0<A16>;
type A21 = A18;
type A23 = [{-a: A0, b: C2<A8>, +c: {}}, A8];
type A24 = {-a: A20, -b: A20, c: C1<A21> | A25 | A1};
type A25 = A6;

// CHECK:{{.*}}regress-union-looping-compare.js:18:25: error: ft: undefined type A14
// CHECK-NEXT:class P1 { f: (number | A14)[]; }
// CHECK-NEXT:                        ^~~
// CHECK-NEXT:{{.*}}regress-union-looping-compare.js:30:1: error: ft: type contains a circular reference to itself
// CHECK-NEXT:type A10 = 2 | [A2, C0<A3>, [A11]] | A10 | [?A1];
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}regress-union-looping-compare.js:42:1: error: ft: type contains a circular reference to itself
// CHECK-NEXT:type A25 = A6;
// CHECK-NEXT:^~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 3 errors. exiting.
// CHECK-NEXT:status=2
