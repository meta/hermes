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

// Untyped code can store any value in an object with an indexer. Every wrong
// one is found when typed code reads it, also if the type is a union.

'use strict';

(function () {

type Dict = {[string]: number | string};

function read(d: Dict): number | string {
  'noinline';
  return d['x'];
}
function readDestructured(d: Dict): number | string {
  'noinline';
  const {x} = d;
  return x;
}
function readWithDefault(d: Dict): number | string {
  'noinline';
  const {x = 'default'} = d;
  return x;
}

function test(f: (d: Dict) => number | string, value: any): void {
  const d: Dict = {};
  const untyped: any = d;
  if (value !== undefined) untyped.x = value;
  try {
    print(typeof f(d), f(d));
  } catch (e) {
    print(typeof value, e.name, e.message);
  }
}

for (const f of [read, readDestructured, readWithDefault]) {
  test(f, 1.5);
  test(f, 'a');
  test(f, true);
  test(f, null);
  test(f, 1n);
  test(f, {});
  test(f, undefined);
}
// CHECK:number 1.5
// CHECK-NEXT:string a
// CHECK-NEXT:boolean TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:bigint TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:undefined TypeError Checked cast failed

// CHECK-NEXT:number 1.5
// CHECK-NEXT:string a
// CHECK-NEXT:boolean TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:bigint TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:undefined TypeError Checked cast failed

// CHECK-NEXT:number 1.5
// CHECK-NEXT:string a
// CHECK-NEXT:boolean TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:bigint TypeError Checked cast failed
// CHECK-NEXT:object TypeError Checked cast failed
// CHECK-NEXT:string default

})();
