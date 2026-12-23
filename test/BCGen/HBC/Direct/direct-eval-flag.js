/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Verify `-direct-eval` CLI routing for both `eval()` and `new Function()`:
// DirectBCGen lowers a 66,000-argument call with a reused constant scratch
// register (fitting in Hermes's 131,072-register stack), whereas IR `-O0`
// keeps ~66,000 live literal registers in the caller frame and throws
// RangeError.
// RUN: %hermes -O %s | %FileCheck --check-prefix=DIRECT %s
// RUN: %hermes -Od %s | %FileCheck --check-prefix=DIRECT %s
// RUN: %hermes -O -direct-eval=0 %s | %FileCheck --check-prefix=IR %s
// RUN: %hermes -Od -direct-eval=0 %s | %FileCheck --check-prefix=IR %s

var args = [];
for (var i = 0; i < 66000; i++) {
  args.push(i);
}
var expr = "(function(a0, a1, a2, a3, a4, a5, a6, a7, a8, a9, a10) { return a10; })(" +
    args.join(",") + ")";

try {
  print("eval: ok:" + (0, eval)(expr));
} catch (e) {
  print("eval: " + e.name);
}

try {
  print("fn: ok:" + new Function("return " + expr + ";")());
} catch (e) {
  print("fn: " + e.name);
}

// DIRECT: eval: ok:10
// DIRECT-NEXT: fn: ok:10

// IR: eval: RangeError
// IR-NEXT: fn: RangeError
