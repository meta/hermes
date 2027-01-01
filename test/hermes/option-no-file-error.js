/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -typed < /dev/null 2>&1) | %FileCheck %s --check-prefix=TYPED
// RUN: (! %hermes -parse-flow < /dev/null 2>&1) | %FileCheck %s --check-prefix=FLOW
// RUN: (! %hermes -parse-ts < /dev/null 2>&1) | %FileCheck %s --check-prefix=TS
// RUN: (! %hermes -transform-ts < /dev/null 2>&1) | %FileCheck %s --check-prefix=TRANSFORM
// RUN: (! %hermes -parse-jsx < /dev/null 2>&1) | %FileCheck %s --check-prefix=JSX
// RUN: (! %hermes -commonjs < /dev/null 2>&1) | %FileCheck %s --check-prefix=CJS
// RUN: (! %hermes -strict < /dev/null 2>&1) | %FileCheck %s --check-prefix=STRICT
// RUN: (! %hermes -b < /dev/null 2>&1) | %FileCheck %s --check-prefix=BYTECODE
// RUN: (! %hermes -dump-ast < /dev/null 2>&1) | %FileCheck %s --check-prefix=OUTPUT
// RUN: echo 'let x: number = 1; print(x);' | %hermes -typed - | %FileCheck %s --check-prefix=STDIN

// The REPL can't follow these options.
// TYPED: error: -typed needs a file, or - for the standard input
// FLOW: error: -parse-flow needs a file, or - for the standard input
// TS: error: -parse-ts needs a file, or - for the standard input
// TRANSFORM: error: -transform-ts needs a file, or - for the standard input
// JSX: error: -parse-jsx needs a file, or - for the standard input
// CJS: error: -commonjs needs a file, or - for the standard input
// STRICT: error: -strict needs a file, or - for the standard input
// BYTECODE: error: -b needs a file, or - for the standard input
// OUTPUT: error: options for the output need a file, or - for the standard input
// STDIN: 1
