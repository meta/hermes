/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Ambiguous `<` type-argument probes must roll back when type parsing emits
// errors (so valid JS comparisons like `x < [-1] > (y)` and `f < [+a] > (c)`
// parse as comparisons, matching Flow's parser), while unambiguous `?.<` type
// arguments and committed Flow generic-arrow type parameters must preserve
// non-fatal diagnostics.

// Valid comparisons that previously misparsed as generic calls with dropped
// tuple-variance errors must roll back and parse as BinaryExpression.
// RUN: printf 'x < [-1] > (y);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s
// RUN: printf 'f < [+a] > (c);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s
// RUN: printf 'f() < [+a] > (c);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s
// RUN: printf 'new F < [+a] > (c);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s

// Unambiguous `?.<` optional-call type arguments must report non-fatal errors.
// RUN: (! printf 'f?.<[+T]>(1);\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=VAR-6 %s
// RUN: (! printf 'f?.<{proto a: T}>(1);\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=PROTO-6 %s

// Invalid non-comparison input after rollback must still report a syntax error
// rather than silently committing a bad type argument list.
// RUN: (! printf 'f<{proto a: T}>(1);\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=JS-ERR %s

// Committed Flow generic-arrow type parameters must preserve non-fatal errors.
// RUN: (! printf '<T: {get f(x: number): number}>(x) => x;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=GET-6 %s
// RUN: (! printf '<T: {get f(x: number): number}>(x) => x;\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=GET-6 %s
// RUN: (! printf '1 ? <T: {get f(x: number): number}>(x) => x : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=GET-10 %s
// RUN: (! printf '1 ? <T: {get f(x: number): number}>(x) => x : 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=GET-10 %s

// Failed type-argument probe with a lexer error in a comparison must report
// the lexer error only once (after rollback).
// RUN: (! printf 'a < 1.a > (1);\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-ONCE %s
// RUN: (! printf 'a < 1.a > (1);\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-ONCE %s

// Failed type-argument probe rolling back to valid comparison must succeed.
// RUN: printf 'f < a + b > (1);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s
// RUN: printf 'f < a + b > (1);\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CMP %s

// CMP: "type": "BinaryExpression",
// CMP: "operator": ">"
// VAR-6: <stdin>:1:6: error: Variance can only be used with labeled tuple elements
// VAR-6: Emitted 1 errors. exiting.
// PROTO-6: <stdin>:1:6: error: invalid 'proto' modifier
// PROTO-6: Emitted 1 errors. exiting.
// JS-ERR: error:
// GET-6: <stdin>:1:6: error: Getter must have 0 parameters
// GET-6: Emitted 1 errors. exiting.
// GET-10: <stdin>:1:10: error: Getter must have 0 parameters
// GET-10: Emitted 1 errors. exiting.
// LEX-ONCE: <stdin>:1:5: error: invalid numeric literal
// LEX-ONCE-NOT: invalid numeric literal
// LEX-ONCE: Emitted 1 errors. exiting.
