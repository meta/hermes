/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -hermes-parser -Xcustom-opt=functionanalysis -Xcustom-opt=typeinference -debug-only=typeinference -dump-ir %s 2>&1 | %FileCheck %s --implicit-check-not="Start Type Inference on {{[0-9]}}"
// REQUIRES: debug_options

// TypeInference puts functions that can influence each other's types in one
// group, and visits all functions of a group until no type changes. Creating a
// closure passes no types, so it must not connect a function with its creator.
// Otherwise a whole bundle would be one group, because the global function
// creates all modules, and one module that needs many rounds would cost as many
// rounds of all the others. The inferred types are the same either way, so only
// the debug output shows the difference.

'use strict';

// The global function.
// CHECK: Start Type Inference on 1 functions

// Two functions that share a variable.
// CHECK: Start Type Inference on 2 functions
register(function sharedVariable() {
  var x;
  register(function () {
    x = 1;
  });
});

// The creator of a class. Its constructor is the last group.
// CHECK: Start Type Inference on 1 functions
register(function createClass() {
  register(class {});
});

// A caller and its callee, which share nothing else.
// CHECK: Start Type Inference on 2 functions
register(function knownCall() {
  function callee() {
    return 1;
  }
  return callee();
});

// The constructor.
// CHECK: Start Type Inference on 1 functions
