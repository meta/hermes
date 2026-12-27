/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xcustom-opt=simplestackpromotion,simplemem2reg,lowergeneratorfunction -dump-ir %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xcustom-opt=simplestackpromotion,simplemem2reg,lowergeneratorfunction %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// p and q are Phis that are used after a yield, so they are stored into
// variables. The stores must come after both Phis.

function* g(c, d) {
  let a = 1, b = 2;
  if (c) {
    a = c;
    b = d;
  }
  const p = a, q = b;
  yield 1;
  yield p + a;
  yield q + b;
}
print(...g(3, 4));
print(...g());

// CHECK-LABEL:generator inner {{.*}}
// CHECK:  [[P1:%[0-9]+]] = PhiInst (:any) {{.*}}
// CHECK-NEXT:  [[P2:%[0-9]+]] = PhiInst (:any) {{.*}}
// CHECK-DAG:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[P1]]: any, {{.*}}
// CHECK-DAG:{{ +}}StoreFrameInst %{{[0-9]+}}: environment, [[P2]]: any, {{.*}}
// CHECK:%BB{{[0-9]+}}:
// CHECK:function_end

// EXEC:1 6 8
// EXEC-NEXT:1 2 4
