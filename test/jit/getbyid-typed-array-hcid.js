/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-hc-id-limit=0 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-hc-id-limit=0 -gc-sanitize-handles=1 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-hc-id-limit=0 -Xdump-jitcode=3 %s | %FileCheck --check-prefix=DUMP %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-hc-id-limit=0 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// No lazy JIT ID can be assigned (-Xjit-hc-id-limit=0), so the
// typed-array tier's preparation gets ID 0 for Uint8Array's root class:
// no tier, taFailed = 1 (2026-12-16 intrinsic getters spec, "Lazy ID").
// getLen's calls 1-16 decline in version 1 and record taSeen 1; call 16
// crosses with progress (taTier 0, taFailed 0), and version 2 is
// compiled with seen 1 tier 0 failed 1 (the DUMP line). Version 2 keeps
// declining; at calls 32, 48 and 64 taFailed == taSeen, so nothing
// progresses, the site's record is unchanged (`changed` was reset by
// the carry-forward), and the third crossing demotes the site. Calls
// 65-160 go through the plain helper.
// NumRecompiles = 1, NumByIdDemotions = 1, NumByIdIntrinsicHits = 0.
// Then a plain object with an own `length`: its class has ID 0 as well,
// so a tier emitted against the root class's ID 0 would take it for a
// typed array.
// Fails if a failed preparation were progress (a recompile at every
// crossing up to the budget of 8), and if the tier were emitted with ID
// 0.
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
  print(drive(getLen, new Uint8Array(3), 160));
  print(getLen({length: 5}));
}
main();

// OUT: 480
// OUT-NEXT: 5
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'getLen' (version 2)
// DUMP-NOT: // Get typed array intrinsic
// DUMP: JIT ById intrinsic sites: seen 1 tier 0 failed 1{{$}}
// DUMP-NOT: (version 3)
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdDemotions: 1{{$}}
// CNT: NumByIdIntrinsicHits: 0{{$}}
