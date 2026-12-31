/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf '@d<T>.e class A {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ARGS
// RUN: (! printf '@d declare let x' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECLARE
// RUN: (! printf '@d()().e class A {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CALL
// RUN: (! printf 'class A { @d<T> static x }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=STATIC
// RUN: (! echo "@d" "!/*"{1..5000}"*/" "class A {}" | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NESTED
// RUN: printf '@d.e!.f() declare class A {}' | %hermesc -parse-ts -dump-ast -pretty=0 -dump-source-location=range - | %FileCheck %s --check-prefix=RANGE

// ARGS: :1:6: error: a property access is not allowed after type arguments
// DECLARE: :1:1: error: only a class can have decorators
// CALL: :1:5: error: 'class' expected in class
// STATIC: :1:13: error:
// NESTED: error: Too many nested expressions/statements/declarations

// The decorator starts at the '@', and its expression after it.
// RANGE: "type":"TSAmbientDeclaration"
// RANGE-SAME: {"type":"Decorator","expression":{"type":"CallExpression"
// RANGE-SAME: "arguments":[],"range":[1,9]},"range":[0,9]}]
// RANGE-SAME: "range":[0,28]}
