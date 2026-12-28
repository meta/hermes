/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Verify native DirectBCGen reifies strict unmapped arguments
// (ReifyArgumentsStrict; arguments.callee throws TypeError) for sloppy
// generators with non-simple parameters under both eager and lazy compilation.
//
// RUN: %hermes -Od -eager %s | %FileCheck --check-prefix=NATIVE %s
// RUN: %hermes -Od -lazy %s | %FileCheck --check-prefix=NATIVE %s
// RUN: %hermes -Od -dump-bytecode %s | %FileCheck --check-prefix=BC-NATIVE %s

function* probe(a = 1) {
  var pad0 = "padding so lazy compilation creates a lazy stub for probe";
  var pad1 = "more padding to comfortably exceed the lazy compilation threshold";
  var pad2 = "and verify strict unmapped arguments persists into lazy mode";
  void (pad0 + pad1 + pad2);
  try {
    yield arguments.callee === probe ? "loose" : "other";
  } catch (e) {
    yield e.name;
  }
}

print(probe().next().value);
// NATIVE: TypeError

// BC-NATIVE: ReifyArgumentsStrict
