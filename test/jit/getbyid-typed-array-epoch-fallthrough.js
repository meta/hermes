/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -gc-sanitize-handles=1 %s | %FileCheck --check-prefix=OUT %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xdump-jitcode=3 %s | %FileCheck --check-prefix=DUMP %s
// RUN: %hermes -Xes6-block-scoping -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=16 -Xjit-max-recompiles=8 -Xjit-emit-counters %s 2>&1 | %FileCheck --check-prefix=CNT %s
// REQUIRES: jit

// A failed epoch guard of the typed-array tier falls through with temp1
// and temp2 intact (2026-12-16 intrinsic getters spec, "JIT tier").
// getLen reads a Uint8Array (length 3). Calls 1-16 decline in version 1;
// call 16 crosses with progress, and version 2 holds the Uint8 tier. Two
// separate calls hit: NumByIdIntrinsicHits 2.
// Then %TypedArray%.prototype.length becomes a data property with value
// 7 (accessor to data: a class change of a flagged prototype, which
// bumps the epoch; the group is invalid from then on). Version 2's tier
// passes its class guard and fails its epoch guard on every later read.
// The 16 reads of the second drive decline into the helper, whose walk
// records a chain entry for the root class at depth 2 (a data property
// on the receiver's prototype's prototype); the 16th decline crosses
// with progress (the chain entry), and version 3 is compiled. taSeen is
// still 1 and taTier 1, so it emits the tier again (the DUMP line), then
// the chain entry. Three separate calls in version 3: the tier's epoch
// guard fails and falls through to the chain entry, which compares the
// receiver ID decoded from temp2 and hits inline: NumByIdChainHits 3,
// reading 7. A failed epoch guard that clobbered temp2 would miss it or
// crash. NumRecompiles = 2.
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
  var u = new Uint8Array(3);
  print(drive(getLen, u, 16), getLen(u), getLen(u));
  Object.defineProperty(
      Object.getPrototypeOf(Uint8Array.prototype), 'length', {value: 7});
  print(drive(getLen, u, 16));
  print(getLen(u), getLen(u), getLen(u));
}
main();

// OUT: 48 3 3
// OUT-NEXT: 112
// OUT-NEXT: 7 7 7
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'getLen' (version 2)
// DUMP: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'getLen' (version 3)
// DUMP: // Get typed array intrinsic (site {{[0-9]+}}, kind 1)
// DUMP: // Get polymorphic chain (1 entries)
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'getLen' (version 3)
// DUMP-NEXT: JIT ById sites: 1 recorded, 1 polymorphic, 1 chain, 0 megamorphic
// DUMP-NEXT: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP-NOT: (version 4)
// CNT: NumRecompiles: 2{{$}}
// CNT: NumByIdChainHits: 3{{$}}
// CNT: NumByIdIntrinsicHits: 2{{$}}
