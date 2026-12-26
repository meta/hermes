/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -O -Xdump-functions=f -dump-ir %s | %FileCheck --match-full-lines %s

// The string goes through the casts one iteration at a time, and all of them
// can succeed. At first type inference sees only `null` as the operand of most
// of them. If a cast got its declared type then, `number` would stay in the
// phis, and the `typeof` would not be folded.

(function main() {
  function f(p: any, q: any): string {
    let x0: any = null;
    let x1: any = null;
    let x2: any = null;
    let x3: any = null;
    let out: any = "ok";
    while (p()) {
      if (q()) {
        out = (x3: number | string);
        break;
      }
      if (q()) x3 = (x2: number | string);
      if (q()) x2 = (x1: number | string);
      if (q()) x1 = (x0: number | string);
      x0 = "s";
    }
    return typeof out;
  }
  globalThis.f = f;
})();

// CHECK-LABEL:function f(p: any, q: any): string [typed]
// CHECK:{{ *}}ReturnInst "string": string
// CHECK-LABEL:function_end
