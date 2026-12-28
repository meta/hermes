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

// The typed-array tier, the string Length block and a poly chain with a
// chain entry at one site (2026-12-16 intrinsic getters spec, "JIT
// tier": a class mismatch falls through with temp1 and temp2 intact).
// getLen is fed, by i % 5, a Uint8Array (length 3), the string 'abcd',
// two object shapes with an own `length` (5 and 6), and an object whose
// `length` (9) is a data property two prototypes up. Version 1
// (compiled before the first call) declines on every call: the typed
// array never fills the read cache entry, strings never use it, the two
// shapes evict each other from it, and the deep object's lookup fills it
// with its holder's class (JSObject.cpp:1357-1359), a third shape, so
// that neither own shape matches after it either. The
// helper records the kind (taSeen 1), sawString, the two own shapes,
// and a chain entry for the deep object's class at depth 2. Call 16
// (i = 15) is the 16th decline: progress, so version 2 holds the
// typed-array tier, the Length block and a poly chain of two own
// entries and one chain entry (the DUMP lines). Sum over i = 0..15:
// 3 * (3 + 4 + 5 + 6 + 9) + 3 = 84.
// Then separate calls in version 2, none of which declines: the typed
// array twice (NumByIdIntrinsicHits 2), the string twice
// (NumByIdStringHits 2), each own shape once (own entries, no counter)
// and the deep object three times: its class fails the typed-array
// tier's class guard, which falls through; the chain entry then reads
// the receiver class from temp2 and hits inline (NumByIdChainHits 3).
// The slow helper would reload the source from the frame, so only that
// inline chain hit proves temp1 and temp2 survived the failed guard.
// NumRecompiles = 1.
function main() {
  function getLen(x) {
    return x.length;
  }
  // n calls of f(arr[i % arr.length]); the sum of the results.
  function cycle(f, arr, n) {
    var r = 0;
    for (var i = 0; i < n; ++i)
      r += f(arr[i % arr.length]);
    return r;
  }
  var ta = new Uint8Array(3);
  var o1 = {length: 5};
  var o2 = {x: 0, length: 6};
  var deep = Object.create(Object.create({y: 0, z: 0, length: 9}));
  print(cycle(getLen, [ta, 'abcd', o1, o2, deep], 16));
  print(
      getLen(ta),
      getLen(ta),
      getLen('abcd'),
      getLen('abcd'),
      getLen(o1),
      getLen(o2),
      getLen(deep),
      getLen(deep),
      getLen(deep));
}
main();

// OUT: 84
// OUT-NEXT: 3 3 4 4 5 6 9 9 9
// DUMP: JIT compilation of FunctionID {{[0-9]+}}, 'getLen' (version 2)
// DUMP: // Get string length (site {{[0-9]+}})
// DUMP: // Get typed array intrinsic (site {{[0-9]+}}, kind 1)
// DUMP: // Get polymorphic chain (3 entries)
// DUMP: JIT successfully compiled FunctionID {{[0-9]+}}, 'getLen' (version 2)
// DUMP-NEXT: JIT ById sites: 1 recorded, 1 polymorphic, 1 chain, 0 megamorphic
// DUMP-NEXT: JIT ById string sites: 1 length, 0 method
// DUMP-NEXT: JIT ById intrinsic sites: seen 1 tier 1 failed 0{{$}}
// DUMP-NOT: (version 3)
// CNT: NumRecompiles: 1{{$}}
// CNT: NumByIdChainHits: 3{{$}}
// CNT: NumByIdStringHits: 2{{$}}
// CNT: NumByIdIntrinsicHits: 2{{$}}
