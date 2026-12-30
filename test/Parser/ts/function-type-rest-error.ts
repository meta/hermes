/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'type F = (...x: A[],) => B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=COMMA %s
// RUN: (! printf 'interface I { m(...x: A[],): B }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=COMMA %s
// RUN: (! printf 'type F = (...x: A[] = []) => B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=INIT %s
// RUN: (! printf 'interface I { m(...x: A[] = []): B }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=INIT %s
// RUN: (! printf 'type F = (...x?: A[]) => B;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT %s
// RUN: (! printf 'interface I { m(...x?: A[]): B }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT %s
// RUN: (! printf 'function f(...x?: A[]): B {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT %s

// Like in functions, a rest parameter of a type can have no comma after it, and
// no initializer, and it can't be optional.
// COMMA: error: ')' expected at end of function type parameters
// INIT: error: rest elemenent may not have a default initializer
// OPT: error: rest element may not be optional
