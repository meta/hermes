/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! echo 'type A = {[mixed in K]: V};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=MAPPED
// RUN: (! echo 'type A = {[string in K]: V};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=MAPPED
// RUN: (! printf 'type A = (keyof \342\200\213: T) => U;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=INVALID
// RUN: (! echo 'type A = () => keyof is;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PREDICATE
// RUN: (! echo 'type A = (void: T) => U;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PARAM

// The parameters of a function type can't have this name.
// PARAM: :1:11: error: identifier expected

// The names of built-in types can't be the names of type parameters.
// MAPPED: :1:12: error: this can't be the name of the type parameter of a mapped type

// The parser looks for the colon first. It must still report this error.
// INVALID: :1:17: error: unrecognized Unicode character \u200b

// This is the start of a predicate, and not the type `is`.
// PREDICATE: :1:24: error: unexpected token in type annotation
