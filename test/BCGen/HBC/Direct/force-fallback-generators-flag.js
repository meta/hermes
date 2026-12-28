/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Verify -Xdirect-force-fallback-generators routes generator/async functions
// through the IR fallback path under BOTH eager and -lazy execution (and
// native -Od without the flag compiles them natively).
//
// Non-simple sloppy parameters in a generator distinguish the two paths:
// - Native DirectBCGen reifies strict unmapped arguments (arguments.callee
//   throws TypeError -> "TypeError").
// - IR fallback selects loose arguments for sloppy functions
//   (arguments.callee === g -> "loose").
//
// RUN: %hermes -Od -eager %s | %FileCheck --check-prefix=NATIVE %s
// RUN: %hermes -Od -lazy %s | %FileCheck --check-prefix=NATIVE %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -eager %s | %FileCheck --check-prefix=FALLBACK %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -lazy %s | %FileCheck --check-prefix=FALLBACK %s
// RUN: %hermes -Od -dump-bytecode %s | %FileCheck --check-prefix=BC-NATIVE %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -dump-bytecode %s | %FileCheck --check-prefix=BC-FALLBACK %s

function* probe(a = 1) {
  var pad0 = "padding so lazy compilation creates a lazy stub for probe";
  var pad1 = "more padding to comfortably exceed the lazy compilation threshold";
  var pad2 = "and verify -Xdirect-force-fallback-generators persists into lazy";
  void (pad0 + pad1 + pad2);
  try {
    yield arguments.callee === probe ? "loose" : "other";
  } catch (e) {
    yield e.name;
  }
}

print(probe().next().value);
// NATIVE: TypeError
// FALLBACK: loose

// Native DirectBCGen reifies strict unmapped arguments for non-simple params
// (ReifyArgumentsStrict); IR fallback emits ReifyArgumentsLoose.
// BC-NATIVE: ReifyArgumentsStrict
// BC-FALLBACK: ReifyArgumentsLoose
