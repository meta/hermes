/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=1 %s 2>&1) | %FileCheck %s

// The lexer stops at the error limit, before `readonly`.
type A = { +# readonly [K in T]: U };
// CHECK: error: empty private identifier
// CHECK: error: too many errors emitted
// CHECK: Emitted 1 errors. exiting.
