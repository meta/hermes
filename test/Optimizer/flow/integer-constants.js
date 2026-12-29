/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ir -typed -fno-std-globals -O %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -dump-ir -typed -fno-std-globals -Xcheck-integer-overflow -O %s | %FileCheck --match-full-lines %s

// IRGen does not trust the value of a variable that has the type of a number
// literal. For a constant, nothing is left of the checks.

'use strict';

(function () {

const SEVEN = 7, MASK = 255, SHIFT = 3;

// CHECK-NOT: {{.*}}Checked cast failed{{.*}}
// CHECK: {{.*}} = BAndInst (:bits32) {{.*}}: bits32, 255: bits32
// CHECK-NOT: {{.*}}Checked cast failed{{.*}}
// CHECK: {{.*}} = UShrInst (:bits32) {{.*}}: bits32, 3: bits32
// CHECK-NOT: {{.*}}Checked cast failed{{.*}}
// CHECK: {{.*}} = BAddInst (:bits32) {{.*}}: bits32, 7: bits32
// CHECK-NOT: {{.*}}Checked cast failed{{.*}}

let result: any = null;
function loop(n: u32): void {
  let u: u32 = n;
  for (let k: u32 = 0; k < n; ++k)
    u = u % SEVEN * k;
  result = u;
  let i: i32 = -5;
  for (let k: u32 = 0; k < n; ++k) {
    const low: u32 = u & MASK;
    u = low * 3;
  }
  result = u;
  for (let k: u32 = 0; k < n; ++k) {
    const high: i32 = (u ^ i) >>> SHIFT;
    i = high - 5;
  }
  result = i;
  for (let k: u32 = 0; k < n; ++k)
    i = (i ^ 1) + SEVEN;
  result = i;
}
globalThis.loop = loop;
globalThis.getResult = (): any => result;

})();
