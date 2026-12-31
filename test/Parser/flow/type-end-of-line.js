/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'type A = B\n/x/;' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=REGEXP
// RUN: printf 'class A { x: T\n@dec y: U }' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=DECORATOR

// `/` and `@` are other tokens after a type than at the start of a statement or
// a class member.
// REGEXP: "expression":{"type":"RegExpLiteral"
// DECORATOR: "decorators":[{"type":"Decorator"
