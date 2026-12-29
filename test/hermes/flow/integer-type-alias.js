/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// The integer types are only named in type aliases here, which the checker
// resolves before all other annotations. There is no array and no generic
// alias of such a type: the checker looks at these again where they are used.

'use strict';

(function () {

type Box = {x: i32};
type OrString = u32 | string;
type Pair = [string, u32];
type Convert = (n: number) => i32;
type Point = {x: i32, y: ?u32};
type Nested = {point: ?Point};

function field(b: Box): number {
  let y = b.x;
  return y + 1;
}
print(field({x: 2147483646}));
// CHECK: 2147483647

function union(x: any): OrString {
  let y: OrString = x;
  return y;
}
print(union(4294967295), union('a'));
// CHECK-NEXT: 4294967295 a
try {
  union(-1);
} catch (e) {
  print(e.message);
}
// CHECK-NEXT: Checked cast failed

function pair(p: Pair): any {
  let y = p[1];
  y += 1;
  return y;
}
print(pair(['a', 2147483648]));
// CHECK-NEXT: 2147483649

function result(f: Convert): any {
  let y = f(5);
  return y / 2;
}
print(result((n) => (n: any)));
// CHECK-NEXT: 2.5

function nested(n: Nested): any {
  const point = n.point;
  if (point == null)
    return 'none';
  let y = point.y;
  return y == null ? point.x >> 1 : y;
}
const point: Point = {x: -5, y: null};
print(nested({point}), nested({point: null}));
// CHECK-NEXT: -3 none
point.y = 4294967295;
print(nested({point}));
// CHECK-NEXT: 4294967295

})();
