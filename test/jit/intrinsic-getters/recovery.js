/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// Deleting %TypedArray%.prototype.length and re-adding the original
// descriptor (2026-12-16 intrinsic getters spec, "JIT tier"): hits
// resume.
// getLen's calls 1-16 decline in version 1 (no tier) and record the
// kind; call 16 crosses with progress, so version 2 holds the tier for
// it. The three separate calls after the drive hit: N = 3.
// The delete changes the flagged holder's class, so the epoch moves and
// the group is invalid: two reads of undefined, no hits. Re-adding the
// descriptor moves the epoch again; the group holds once more, but the
// tier's epoch guard compares the valid epoch the helper last recorded:
// the first of the four reads after it misses, and the helper
// revalidates out of line; the other three hit inline, M = 4 - 1 = 3.
// NumByIdIntrinsicHits = N + M = 6.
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
  var TA = Object.getPrototypeOf(Uint8Array.prototype);
  var desc = Object.getOwnPropertyDescriptor(TA, 'length');
  var u = new Uint8Array(4);
  print(drive(getLen, u, 16));
  print(getLen(u), getLen(u), getLen(u));
  delete TA.length;
  print(getLen(u), getLen(u));
  Object.defineProperty(TA, 'length', desc);
  print(getLen(u), getLen(u), getLen(u), getLen(u));
}
main();

// OUT: 64
// OUT-NEXT: 4 4 4
// OUT-NEXT: undefined undefined
// OUT-NEXT: 4 4 4 4
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdIntrinsicHits: 6{{$}}
