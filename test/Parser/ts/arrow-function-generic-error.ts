/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf '<T, U>(x: T y): U => x;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=PARAM %s
// RUN: (! printf 'a ? <T, U>(x) : y => 1;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=COLON %s
// RUN: (! printf '<T = A>x;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=PAREN %s

// These can't be type assertions, so the errors are those of an arrow function.
// PARAM: <stdin>:1:13: error: ')' expected at end of parenthesized expression
// PAREN: <stdin>:1:8: error: '(' expected in arrow function
// COLON: <stdin>:1:23: error: ':' expected in arrow function
