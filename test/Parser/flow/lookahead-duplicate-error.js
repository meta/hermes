/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Speculative Flow/TS SavePoint lookaheads (TS type predicates, Flow async
// component/hook checks, Flow match-statement probes, and Flow `infer A
// extends` probes) must buffer diagnostics before advancing so rolled-back
// attempts do not duplicate lexer or parser errors, while committed attempts
// preserve their diagnostics.

// TS type-predicate lookahead rollback.
// RUN: (! printf 'type A = T \001;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=TS-PRED-ROLLBACK %s
// TS type-predicate lookahead commit with lexer error before 'is'.
// RUN: (! printf 'type F = (x: any) => x \001is string;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=TS-PRED-COMMIT %s

// Flow async component/hook lookahead rollbacks.
// RUN: (! printf 'async \001;\n' | %hermesc -parse-flow -Xparse-component-syntax -dump-ast - 2>&1) | %FileCheck --check-prefix=ASYNC-COMP %s
// RUN: (! printf 'export default async \001;\n' | %hermesc -parse-flow -Xparse-component-syntax -dump-ast - 2>&1) | %FileCheck --check-prefix=ASYNC-COMP-EXP %s

// Flow match-statement lookahead rollback vs commit.
// RUN: (! printf 'match(1.a);\n' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck --check-prefix=MATCH-LEX %s
// RUN: (! printf 'match(new x?.b());\n' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck --check-prefix=MATCH-OPT %s
// RUN: (! printf 'match(1.a) { 1 => { 2 } }\n' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck --check-prefix=MATCH-LEX %s
// RUN: (! printf 'match(new x?.b()) { 1 => { 2 } }\n' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck --check-prefix=MATCH-OPT %s
// RUN: (! printf 'match(1 +\n' | %hermesc -parse-flow -Xparse-flow-match -dump-ast - 2>&1) | %FileCheck --check-prefix=MATCH-FATAL %s

// Flow `infer A extends` lookahead rollback vs commit vs fatal failure.
// RUN: (! printf 'type X = infer A extends {get f(x: number): number} ? C : D;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-GET %s
// RUN: (! printf 'type X = T extends [infer A extends 1.a ? C : D] ? 1 : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-LEX %s
// RUN: (! printf 'type X = T extends (infer A extends \001B ? C : D) ? 1 : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-UNI %s
// RUN: (! printf 'type X = T extends (infer A extends {get f(x: number): number}) ? C : D;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-COMMIT %s
// RUN: (! printf 'type X = T extends infer A extends [number string] ? C : D;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-NOCOND-TUPLE %s
// RUN: (! printf 'type X = T extends infer A extends \001 ? C : D;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=INFER-NOCOND-UNI %s

// TS-PRED-ROLLBACK: <stdin>:1:12: error: unrecognized Unicode character \u1
// TS-PRED-ROLLBACK-NOT: unrecognized Unicode character
// TS-PRED-ROLLBACK: Emitted 1 errors. exiting.

// TS-PRED-COMMIT: <stdin>:1:24: error: unrecognized Unicode character \u1
// TS-PRED-COMMIT-NOT: unrecognized Unicode character
// TS-PRED-COMMIT: Emitted 1 errors. exiting.

// ASYNC-COMP: <stdin>:1:7: error: unrecognized Unicode character \u1
// ASYNC-COMP-NOT: unrecognized Unicode character
// ASYNC-COMP: Emitted 1 errors. exiting.

// ASYNC-COMP-EXP: <stdin>:1:22: error: unrecognized Unicode character \u1
// ASYNC-COMP-EXP-NOT: unrecognized Unicode character
// ASYNC-COMP-EXP: Emitted 1 errors. exiting.

// MATCH-LEX: <stdin>:1:7: error: invalid numeric literal
// MATCH-LEX-NOT: invalid numeric literal
// MATCH-LEX: Emitted 1 errors. exiting.

// MATCH-OPT: <stdin>:1:12: error: Constructor calls may not contain an optional chain
// MATCH-OPT-NOT: Constructor calls may not contain an optional chain
// MATCH-OPT: Emitted 1 errors. exiting.

// INFER-GET: <stdin>:1:27: error: Getter must have 0 parameters
// INFER-GET-NOT: Getter must have 0 parameters
// INFER-GET: Emitted 1 errors. exiting.

// INFER-LEX: <stdin>:1:37: error: invalid numeric literal
// INFER-LEX-NOT: invalid numeric literal
// INFER-LEX: Emitted 1 errors. exiting.

// INFER-UNI: <stdin>:1:37: error: unrecognized Unicode character \u1
// INFER-UNI-NOT: unrecognized Unicode character
// INFER-UNI: Emitted 1 errors. exiting.

// INFER-COMMIT: <stdin>:1:38: error: Getter must have 0 parameters
// INFER-COMMIT-NOT: Getter must have 0 parameters
// INFER-COMMIT: Emitted 1 errors. exiting.

// MATCH-FATAL: <stdin>:2:1: error: invalid expression
// MATCH-FATAL: Emitted 1 errors. exiting.

// INFER-NOCOND-TUPLE: <stdin>:1:44: error: ']' expected at end of tuple type annotation
// INFER-NOCOND-TUPLE: Emitted 1 errors. exiting.

// INFER-NOCOND-UNI: <stdin>:1:36: error: unrecognized Unicode character \u1
// INFER-NOCOND-UNI: <stdin>:1:42: error: '?' expected in conditional type
// INFER-NOCOND-UNI: Emitted 2 errors. exiting.
