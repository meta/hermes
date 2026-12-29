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

// An index past the end of a string reads a property of String.prototype, where
// untyped code can store any value. Typed code only gets strings.

'use strict';

(function () {

function read(s: string, i: number): string {
  'noinline';
  return s[i];
}

function test(value: any): void {
  const proto: any = String.prototype;
  if (value !== undefined) proto[5] = value;
  try {
    print(typeof read('abc', 5), read('abc', 5));
  } catch (e) {
    print(typeof value, e.name, e.message);
  }
  delete proto[5];
}

print(read('abc', 2));
// CHECK:c
test('x');
// CHECK-NEXT:string x
test(1.5);
// CHECK-NEXT:number TypeError Checked cast failed
test(true);
// CHECK-NEXT:boolean TypeError Checked cast failed
test(null);
// CHECK-NEXT:object TypeError Checked cast failed
test(1n);
// CHECK-NEXT:bigint TypeError Checked cast failed
test({});
// CHECK-NEXT:object TypeError Checked cast failed
test(undefined);
// CHECK-NEXT:undefined TypeError Checked cast failed

})();
