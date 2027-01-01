/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'function* g() { y\\u0069eld 1; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=YIELD
// RUN: (! printf 'async function f() { \\u0061wait x; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=AWAIT
// RUN: (! printf 'var \\u0069f;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAME
// RUN: (! printf '"use strict"; st\\u0061tic;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=STRICT
// RUN: (! printf '\\u0074ype A = B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TYPE
// RUN: (! printf '\\u0074ype A = B;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TYPE
// RUN: (! printf 'async function f() { await \\u0075sing x = 1; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=USING
// RUN: (! printf 'type A = n\\u0075ll;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NULL
// RUN: (! printf 'type A = n\\u0075ll;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NULL
// RUN: (! printf 'type A = n\\u0075mber;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NUMBER
// RUN: (! printf 'type A = n\\u0075mber;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NUMBER
// RUN: (! printf 'type A = k\\u0065yof B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=KEYOF
// RUN: (! printf 'type A = k\\u0065yof B;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=KEYOF
// RUN: (! printf 'x \\u0061s B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CAST
// RUN: (! printf 'type A = {g\\u0065t x(): B};' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TSGET
// RUN: (! printf 'type A = {g\\u0065t x(): B};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=GET

// A keyword can't contain escapes.
\u0069f (x) y;
// CHECK: {{.*}}:[[@LINE-1]]:1: error: invalid expression

// YIELD: :1:17: error: Unexpected usage of 'yield' as an identifier reference
// AWAIT: :1:33: error: ';' expected
// NAME: :1:5: error: 'identifier' expected in declaration
// STRICT: :1:15: error: invalid expression
// TYPE: :1:11: error: ';' expected
// USING: :1:39: error: ';' expected
// NULL: :1:10: error: unexpected token in type annotation
// GET: :1:20: error: ':' or '?' expected in property type annotation
// NUMBER: :1:10: error: the name of a built-in type can't contain escapes
// KEYOF: :1:21: error: ';' expected
// CAST: :1:3: error: ';' expected
// TSGET: :1:20: error: '}' expected at end of object type
