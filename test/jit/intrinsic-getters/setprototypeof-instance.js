/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// Object.setPrototypeOf on an emitted Uint8Array site's receiver
// (2026-12-16 intrinsic getters spec, "JIT tier", review focus 1).
// getLen's calls 1-16 decline in version 1 (no tier) and record the
// kind; call 16 crosses with progress, so version 2 holds the tier for
// it. The three separate calls after the drive hit: N = 3.
// setPrototypeOf gives u a class of its own, so the tier's class guard
// fails and the three reads of u see the new parent's getter (99): no
// hits. u was never a prototype, so it is not flagged cached-using-epoch
// and the change bumps no epoch (JSObject.cpp:363-368): the two reads of
// another Uint8Array still hit, M = 2.
// NumByIdIntrinsicHits = N + M = 5.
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
  Object.setPrototypeOf(u, {
    get length() {
      return 99;
    },
  });
  print(getLen(u), getLen(u), getLen(u));
  var v = new Uint8Array(5);
  print(getLen(v), getLen(v));
}
main();

// OUT: 64
// OUT-NEXT: 4 4 4
// OUT-NEXT: 99 99 99
// OUT-NEXT: 5 5
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdIntrinsicHits: 5{{$}}
