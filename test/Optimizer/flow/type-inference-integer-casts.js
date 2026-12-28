/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -Xdump-functions=f -dump-ir %s | %FileCheck --match-full-lines %s

// The value 1 goes through the casts to `number` one iteration at a time. Once
// it has reached a cast, the type of the cast is that of the value, `uint31`. If
// a cast got its declared type before that, `number` would stay in the phis.

(function main() {
  function f(p: any, q: any): any {
    let x0: any = undefined;
    let x1: any = undefined;
    let x2: any = undefined;
    let x3: any = undefined;
    let x4: any = undefined;
    while (p()) {
      if (q()) x4 = (x3: number);
      if (q()) x3 = (x2: number);
      if (q()) x2 = (x1: number);
      if (q()) x1 = (x0: number);
      x0 = 1;
    }
    return x4;
  }
  globalThis.f = f;
})();

// CHECK-LABEL:function f(p: any, q: any): undefined|uint31 [typed]
// CHECK-NOT:{{.*}}PhiInst (:{{.*}}number{{.*}}
// CHECK:{{.*}}PhiInst (:undefined|uint31){{.*}}
// CHECK-NOT:{{.*}}PhiInst (:{{.*}}number{{.*}}
// CHECK-LABEL:function_end
