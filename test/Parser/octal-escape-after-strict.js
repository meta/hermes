/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: %hermesc -parse-flow -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: %hermesc -parse-ts -dump-ast -pretty=0 %s | %FileCheck %s

// With types, the parser scans each statement to look for a type or an arrow
// function, and then goes back. The octal escapes are valid, because they are
// before or after the strict functions.
async(function() { 'use strict'; }, '\1');
c ? (a = function() { 'use strict'; }) : b => '\1';
// CHECK: "directive":"use strict"
// CHECK-SAME: "directive":"use strict"
