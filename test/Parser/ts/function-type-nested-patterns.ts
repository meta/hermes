/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast %s | %FileCheck %s

// Function types in the initializers of patterns, nested 30 times. The time must
// not double with each level.
// CHECK: TSFunctionType
let a: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: ({a = (x: A) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C) => 1}: B) => C;
