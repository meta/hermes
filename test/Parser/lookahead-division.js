/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %python -c "print('async / f(\'[\');' * 20000)" | %hermesc -dump-ast -pretty=0 - | %FileCheck %s

// This must not scan the rest of the line for the end of a regular expression
// after each `async`, which takes quadratic time.
// CHECK: {"type":"Program","body":[{"type":"ExpressionStatement","expression":{"type":"BinaryExpression"
