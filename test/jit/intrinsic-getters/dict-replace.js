/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// %TypedArray%.prototype in dictionary mode, then an in-place
// replacement of its `length` getter (2026-12-16 intrinsic getters spec,
// "JIT tier"): the dictionary keeps its class, and the accessor store
// moves the epoch (JSObject.cpp:3662-3670).
// Before getLen runs, main's two loops add and then delete 100
// properties on %TypedArray%.prototype, which puts it in dictionary mode
// (as test/hermes/intrinsic-getters/dict-replace.js does); the group
// still holds.
// getLen's calls 1-16 decline in version 1 (no tier) and record the
// kind; call 16 crosses with progress, so version 2 holds the tier for
// it. The three separate calls after the drive hit: N = 3.
// After the replacement the tier's epoch guard fails; the helper finds
// the group invalid and calls the new getter: 5 three times, no hits.
// NumByIdIntrinsicHits = N = 3.
// The mutated reads decline (fewer than 16 in version 2, so no further
// crossing). main recompiles once too: its loops' PutByVal site declines
// on every iteration, and at the first crossing the GetById of
// `getPrototypeOf`, cold when main's version 1 was compiled before any
// call, has warmed: cold-cache progress (JitCompiler.cpp, the
// coldReadCacheIdxs check). NumRecompiles = 1 + 1 = 2.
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
  for (var i = 0; i < 100; ++i)
    TA['p' + i] = i;
  for (var i = 0; i < 100; ++i)
    delete TA['p' + i];
  var u = new Uint8Array(4);
  print(drive(getLen, u, 16));
  print(getLen(u), getLen(u), getLen(u));
  Object.defineProperty(TA, 'length', {
    get() {
      return 5;
    },
  });
  print(getLen(u), getLen(u), getLen(u));
}
main();

// OUT: 64
// OUT-NEXT: 4 4 4
// OUT-NEXT: 5 5 5
// CNT: NumRecompiles: 2{{$}}
// CNT: NumByIdIntrinsicHits: 3{{$}}
