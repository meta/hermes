/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'type A = ({...b: C[]}) => D' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=REST
// RUN: (! printf 'if (a) function f(): T;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=IF
// RUN: (! printf 'let a: x is T;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PREDICATE
// RUN: (! printf 'a = function f(): T;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=EXPRESSION
// RUN: (! printf 'function f() g;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=SEMI
// RUN: (! printf 'function f?();' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAME
// RUN: (! printf 'function f?() {}' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAME
// RUN: (! printf 'class A { set x(this) {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=SETTER
// RUN: (! printf 'function f(this: T x) {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=COMMA
// RUN: (! printf 'function f(this: T x) {}' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=COMMA
// RUN: (! printf 'function f();' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=FLOW

// IF: :1:8: error: a function without a body cannot be declared in an if statement

// A type predicate is only allowed as a return type.
// PREDICATE: :1:10: error: ';' expected

// A function without a body must be a declaration, and end there.
// EXPRESSION: :1:20: error: '{' expected in function expression
// SEMI: :1:14: error: '{' expected in function declaration
// FLOW: :1:13: error: '{' expected in function declaration

// NAME: :1:11: error: '(' expected at start of function parameter list
// COMMA: :1:20: error: ')' expected at end of function parameter list
// SETTER: :1:17: error: a setter must have another parameter than 'this'

// No element of a pattern can have a type in a function type.
// REST: :1:12: error: invalid property name
