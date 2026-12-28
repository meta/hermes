/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// Redefining %TypedArray%.prototype.length in place with a getter
// returning 42 (2026-12-16 intrinsic getters spec, "JIT tier", review
// focus 5): the holder keeps its class, and the accessor store bumps the
// epoch (JSObject.cpp:3662-3670).
// getLen's calls 1-16 decline in version 1 (no tier) and record the
// kind; call 16 crosses with progress, so version 2 holds the tier for
// it. The three separate calls after the drive hit: N = 3.
// After the redefinition the tier's class guard passes and its epoch
// guard fails; the helper finds the group invalid and the read calls the
// new getter: 42 three times, no hits.
// NumByIdIntrinsicHits = N = 3.
// The mutated reads decline (fewer than 16 in version 2, so no further
// crossing): NumRecompiles = 1.
function main() {
  function getLen(a) {
    return a.length;
  }
  // n calls of f(x); the sum of the results.
  function drive(f, x, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(x);
    return r;
  }
  var u = new Uint8Array(4);
  print(drive(getLen, u, 16));
  print(getLen(u), getLen(u), getLen(u));
  var TA = Object.getPrototypeOf(Uint8Array.prototype);
  Object.defineProperty(TA, 'length', {
    get() {
      return 42;
    },
  });
  print(getLen(u), getLen(u), getLen(u));
}
main();

// OUT: 64
// OUT-NEXT: 4 4 4
// OUT-NEXT: 42 42 42
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdIntrinsicHits: 3{{$}}
