/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s

interface A {
  b: {c: number};
}
let x: A | undefined;

// The optional chain goes on after the `!`, but not after parentheses.
print(x?.b!.c);
// CHECK: undefined
try {
  (x?.b!).c;
} catch (e) {
  print(e.name);
}
// CHECK-NEXT: TypeError

const y = {f() { return this === y; }, g: undefined};
print(y?.f!(), (y?.f)!(), y?.g?.h!());
// CHECK-NEXT: true true undefined

x! = {b: {c: 1}} satisfies A;
x!.b!.c++;
print(x.b.c!);
// CHECK-NEXT: 2

const id = <T>(y: T): T => y;
const idNumber = id<number>;
print(idNumber(3), id?.<number>(4), String.raw<number>`${5}`);
// CHECK-NEXT: 3 4 5
