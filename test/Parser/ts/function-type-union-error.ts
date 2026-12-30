/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'let a: A | (x) => B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=ARROW %s
// RUN: (! printf 'let a: (readonly);' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=READONLY %s
// RUN: (! printf 'let a: unique;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=UNIQUE %s

// A function type in a union needs parentheses.
// ARROW: <stdin>:1:16: error: ';' expected

// The operators are never names of types.
// READONLY: <stdin>:1:17: error: unexpected token in type annotation
// UNIQUE: <stdin>:1:14: error: unexpected token in type annotation
