/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'class A implements {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=CLASS %s
// RUN: (! printf 'class A implements if {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=CLASS %s
// RUN: (! printf 'class A implements B, {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=COMMA %s
// RUN: (! printf 'interface A extends if {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines --check-prefix=INTERFACE %s

// CLASS: <stdin>:1:20: error: 'identifier' expected in class 'implements'
// COMMA: <stdin>:1:23: error: 'identifier' expected in class 'implements'
// INTERFACE: <stdin>:1:21: error: 'identifier' expected in interface 'extends'
