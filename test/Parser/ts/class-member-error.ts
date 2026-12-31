/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'class A { x: T y: U }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=SEMI
// RUN: (! printf 'class A { x!() {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DEFINITE
// RUN: (! printf 'class A { accessor m() {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ACCESSOR
// RUN: (! printf 'class A { accessor static {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ACCESSOR
// RUN: (! printf 'class A { accessor [k: string]: T }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ACCESSOR
// RUN: (! printf 'class A { constructor?() {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CONSTRUCTOR
// RUN: (! printf 'class A { m() n() {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=BODY
// RUN: (! printf 'class A { declare static { let {x}; } }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=BLOCK
// RUN: (! printf 'class A { private static {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=BLOCK
// RUN: (! printf 'class A { declare static {} }' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=BLOCK
// RUN: (! printf 'class A: T {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAME
// RUN: (! printf 'x = abstract class {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=EXPRESSION
// RUN: (! printf 'class A { @d [k: string]: T }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECORATOR
// RUN: (! printf 'class A { m(); }' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=FLOW

class A {
  abstract m() {}
  abstract x = 1;
  abstract #y: T;
  declare #z: T;
}
// CHECK: {{.*}}class-member-error.ts:[[@LINE-5]]:3: error: an abstract method can't have a body
// CHECK: {{.*}}class-member-error.ts:[[@LINE-5]]:16: error: an abstract property can't have an initializer
// CHECK: {{.*}}class-member-error.ts:[[@LINE-5]]:3: error: 'abstract' and 'declare' cannot be used with a private identifier
// CHECK: {{.*}}class-member-error.ts:[[@LINE-5]]:3: error: 'abstract' and 'declare' cannot be used with a private identifier
// CHECK: Emitted 4 errors. exiting.

// SEMI: :1:16: error: ';' expected after class property
// DEFINITE: :1:13: error: ';' expected after class property
// ACCESSOR: :1:11: error: 'accessor' is only allowed for a property
// CONSTRUCTOR: :1:22: error: ';' expected after class property
// BODY: :1:15: error: '{' expected in method definition
// BLOCK: :1:11: error: a static block can't have modifiers
// NAME: :1:8: error: '{' expected in class definition
// EXPRESSION: :1:14: error: unexpected token after assignment expression
// DECORATOR: :1:11: error: an index signature can't have a decorator
// FLOW: :1:14: error: '{' expected in method definition
