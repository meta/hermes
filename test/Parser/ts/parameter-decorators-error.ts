/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'class A { m(@d ...x, y) {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=REST
// RUN: (! printf 'class A { async m(x, @d(await y) z) {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=AWAIT
// RUN: (! printf '(@d x) => 1' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ARROW

// REST: :1:20: error: ')' expected at end of function parameter list
// The class isn't in an async function.
// AWAIT: :1:31: error: ')' expected at end of function call
// This is taken for a class with a decorator.
// ARROW: :1:5: error: 'class' expected in class
