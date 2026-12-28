/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// Object.seal, then Object.freeze, of %TypedArray%.prototype and
// Uint8Array.prototype (2026-12-16 intrinsic getters spec, "JIT tier"):
// values are unchanged and hits resume.
// getLen's calls 1-16 decline in version 1 (no tier) and record the
// kind; call 16 crosses with progress, so version 2 holds the tier for
// it. The three separate calls after the drive hit: N = 3.
// Each change of a flagged holder's class moves the epoch, and the
// group still holds. The first read after the seals misses the tier's
// epoch guard and the helper revalidates out of line; the other two hit
// inline: 3 - 1 = 2. The same after the freezes: 3 - 1 = 2. M = 4.
// NumByIdIntrinsicHits = N + M = 7.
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
  var protos = [
    Object.getPrototypeOf(Uint8Array.prototype),
    Uint8Array.prototype,
  ];
  var u = new Uint8Array(4);
  print(drive(getLen, u, 16));
  print(getLen(u), getLen(u), getLen(u));
  Object.seal(protos[0]);
  Object.seal(protos[1]);
  print(getLen(u), getLen(u), getLen(u));
  Object.freeze(protos[0]);
  Object.freeze(protos[1]);
  print(getLen(u), getLen(u), getLen(u), Object.isFrozen(protos[0]));
}
main();

// OUT: 64
// OUT-NEXT: 4 4 4
// OUT-NEXT: 4 4 4
// OUT-NEXT: 4 4 4 true
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdIntrinsicHits: 7{{$}}
