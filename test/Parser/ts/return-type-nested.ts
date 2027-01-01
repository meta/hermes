/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty=0 %s | %FileCheck %s

// The parser reads the body of `b => {}` twice, first as the one of an async
// function, where `await` isn't a name. Then the return type isn't valid.
x ? async (a) : b => { return c ? (y): {[await]: T} => y : 1; };
// CHECK: "returnType":{"type":"TSTypeAnnotation"
x ? async (a) : b => { return f<{[await]: T}>(1); };
// CHECK-SAME: {"type":"CallExpression","callee":{"type":"Identifier","name":"f"}
x ? async (a) : b => { let d: ({[await]: c}) => T; };
// CHECK-SAME: "type":"TSFunctionType"

// The parser reads this first as the pattern of a parameter, and conditional
// types aren't possible in it after `extends`.
type A = B extends ({[f<C extends D ? E : F>(1)]: x}) ? G : H;
// CHECK-SAME: "extendsType":{"type":"TSTypeLiteral"
x ? (y): B extends ({[async (a: C extends D ? E : F): G => 1]: z}) ? H : I => 1 : 1;
// CHECK-SAME: "extendsType":{"type":"TSTypeLiteral"

// This must not take exponential time.
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
c ? (x) : {[c ? (x) : {[c ? (x) : {[c ? (x) : {[
1
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
]: 1}]: 1}]: 1}]: 1}
;
