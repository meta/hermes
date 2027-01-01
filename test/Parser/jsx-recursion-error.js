/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %python -c "print('<a>' * 100000)" | %hermesc -parse-jsx -dump-ast - 2>&1) | %FileCheck %s
// RUN: (! %python -c "print('<>' * 100000)" | %hermesc -parse-jsx -dump-ast - 2>&1) | %FileCheck %s
// RUN: (! %python -c "print('<a' + '.a' * 100000 + '/>')" | %hermesc -parse-jsx -dump-ast - 2>&1) | %FileCheck %s

// The parser must not overflow the stack.
// CHECK: error: Too many nested expressions/statements/declarations
