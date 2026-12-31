/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -basic-block-profiling -emit-binary -out=%t.hbc %s
// RUN: %hermes -basic-block-profiling -profiling-out=%t.json %t.hbc
// RUN: %hbcdump %t.hbc -profile-file=%t.json -c "block;quit" | %FileCheck --match-full-lines %s
// REQUIRES: basic_block_profiler

// Read a profile of a function with a loop, whose jump goes backward.

function loop(n) {
  var sum = 0;
  for (var i = 0; i < n; ++i) {
    if (i % 3)
      sum += i;
    else
      sum -= 1;
  }
  return sum;
}
loop(30);
// CHECK-LABEL: Inst(#) {{.*}}ProfileIndex{{.*}}
// CHECK-NEXT: 120 {{.*}} 30 {{ *}}30.0 {{ *}}3 {{ *}}loop(1) {{.*}}
// CHECK-NEXT: 90 {{.*}} 30 {{ *}}30.0 {{ *}}5 {{ *}}loop(1) {{.*}}
// CHECK-NEXT: 40 {{.*}} 20 {{ *}}20.0 {{ *}}2 {{ *}}loop(1) {{.*}}
// CHECK-NEXT: 30 {{.*}} 10 {{ *}}10.0 {{ *}}1 {{ *}}loop(1) {{.*}}
