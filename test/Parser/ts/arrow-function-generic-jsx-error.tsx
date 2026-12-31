/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf '<T extends A>(x);' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=ARROW %s
// RUN: (! printf '<T extends A>x</T>;' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=PAREN %s
// RUN: (! printf '<T, U>{x}</T>;' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=PAREN2 %s
// RUN: (! printf '<T,>(x: A y) => x;' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=INNER %s
// RUN: (! printf 'c ? <T,>(x): => x : y;' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=RETURN %s
// RUN: (! printf 'x = async <T>(y) => 1;' | %hermesc -parse-ts -parse-jsx -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=ASYNC %s

// These are never parsed as elements, even if there is no arrow.
// ARROW: <stdin>:1:17: error: '=>' expected in arrow function
// PAREN: <stdin>:1:14: error: '(' expected in arrow function
// PAREN2: <stdin>:1:7: error: '(' expected in arrow function
// INNER: <stdin>:1:11: error: {{.*}}
// RETURN: <stdin>:1:14: error: {{.*}}

// This is always a call.
// ASYNC: <stdin>:1:5: error: invalid arrow function parameter list
