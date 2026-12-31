/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -lazy %s | %FileCheck %s --match-full-lines

// In loose mode, `let` can be a name at the start of the head of a loop.

print('names');
// CHECK-LABEL: names

var let;

for (let in {a: 1, b: 2}) print(let);
// CHECK-NEXT: a
// CHECK-NEXT: b

for (let = 0; let < 2; ++let) print(let);
// CHECK-NEXT: 0
// CHECK-NEXT: 1

for (let; let < 4; let++) print(let);
// CHECK-NEXT: 2
// CHECK-NEXT: 3

let = {};
for (let.x in {c: 1}) ;
print(let.x);
// CHECK-NEXT: c

for (let instanceof Object; let; let = null) print('instanceof');
// CHECK-NEXT: instanceof

for ((let) of [5]) print(let);
// CHECK-NEXT: 5

let = 8;
// This isn't a regular expression.
let / 2;
for (let / 2; let; let = 0) print(let / 2);
// CHECK-NEXT: 4

print('declarations');
// CHECK-LABEL: declarations

for (let of of [1]) print(of);
// CHECK-NEXT: 1

for (let of = 2; of; of = 0) print(of);
// CHECK-NEXT: 2

for (let index in {d: 1}) print(index);
// CHECK-NEXT: d

for (let
  [x] of [[3]]) print(x);
// CHECK-NEXT: 3

for (let /* comment */ y of [4]) print(y);
// CHECK-NEXT: 4

print(let);
// CHECK-NEXT: 0
