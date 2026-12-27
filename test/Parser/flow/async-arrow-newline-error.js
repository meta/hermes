/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// A line terminator before `=>` in an async arrow function must report a syntax
// error rather than hitting an assertion in parseArrowFunctionExpression.

// RUN: (! printf 'async (x)\n=> 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NL-EXPR %s
// RUN: (! printf 'async <T>(x)\n=> 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NL-EXPR %s
// RUN: (! printf 'async (x): number\n=> 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NL-SEMI %s

// NL-EXPR: <stdin>:2:1: error: invalid expression
// NL-SEMI: <stdin>:1:10: error: ';' expected
