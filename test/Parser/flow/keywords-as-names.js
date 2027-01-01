/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-component-syntax -dump-ast -pretty=0 %s | %FileCheck %s

// The names of types and the words that start a type can also be the names of
// parameters, elements of tuples and keys.
type A = (bool: T, mixed?: T, ...undefined: T) => U;
// CHECK: "params":[{"type":"FunctionTypeParam","name":{"type":"Identifier","name":"bool"}
// CHECK-SAME: "name":{"type":"Identifier","name":"mixed"}
// CHECK-SAME: "optional":true
// CHECK-SAME: "rest":{"type":"FunctionTypeParam","name":{"type":"Identifier","name":"undefined"}
type B = (keyof?: T, infer: T) => U;
// CHECK-SAME: "name":{"type":"Identifier","name":"keyof"}
// CHECK-SAME: "name":{"type":"Identifier","name":"infer"}
type C = [bigint: T, never?: T, void: T, ...typeof: T];
// CHECK-SAME: "label":{"type":"Identifier","name":"bigint"}
// CHECK-SAME: "label":{"type":"Identifier","name":"never"}
// CHECK-SAME: "label":{"type":"Identifier","name":"void"}
// CHECK-SAME: "label":{"type":"Identifier","name":"typeof"}
type D = {[unknown: T]: U, [interface: T]: U};
// CHECK-SAME: "id":{"type":"Identifier","name":"unknown"}
// CHECK-SAME: "id":{"type":"Identifier","name":"interface"}
type E = {[component in T]: U};
// CHECK-SAME: "keyTparam":{"type":"TypeParameter","name":"component"

// These are types.
type F = (keyof T, renders? T | U) => {[keyof T]: U};
// CHECK-SAME: {"type":"KeyofTypeAnnotation"
// CHECK-SAME: {"type":"UnionTypeAnnotation","types":[{"type":"TypeOperator","operator":"renders?"
// CHECK-SAME: "key":{"type":"KeyofTypeAnnotation"

// These are predicates.
function f(component: T): component is U {}
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"component"}
function g(hook: T): hook is
  U {}
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"hook"}
function h(interface: T): interface is U {}
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"interface"}

// These aren't, because of the new line.
type K = () => a
is(b);
// CHECK-SAME: {"type":"CallExpression","callee":{"type":"Identifier","name":"is"}
type L = () => asserts
c();
// CHECK-SAME: {"type":"CallExpression","callee":{"type":"Identifier","name":"c"}
type M = () => implies
d();
// CHECK-SAME: {"type":"CallExpression","callee":{"type":"Identifier","name":"d"}

// Without parameters, `hook` is the name of a type.
let x: hook = f;
// CHECK-SAME: {"type":"GenericTypeAnnotation","id":{"type":"Identifier","name":"hook"}
let y: hook () => T = f;
// CHECK-SAME: {"type":"HookTypeAnnotation"
f as hook as T;
// CHECK-SAME: {"type":"AsExpression","expression":{"type":"AsExpression"
for (let z: hook of f) ;
// CHECK-SAME: {"type":"ForOfStatement"
let h1: hook
f => 1;
// CHECK-SAME: {"type":"GenericTypeAnnotation","id":{"type":"Identifier","name":"hook"}
let h2: hook
(T) => U;
// CHECK-SAME: {"type":"HookTypeAnnotation"
type G = [(A): B];
// CHECK-SAME: "label":{"type":"Identifier","name":"A"}
type N = component(...void: T);
// CHECK-SAME: {"type":"ComponentTypeParameter","name":{"type":"Identifier","name":"void"}

// These words can be the parameter of a predicate.
type P = (keyof: T) => keyof is U;
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"keyof"}
type Q = (infer: T) => infer is U;
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"infer"}
function i(renders: T): renders is U {}
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"renders"}
type R = (this: T) => asserts this is U;
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"this"},"typeAnnotation":{"type":"GenericTypeAnnotation"
type S = {[true: T]: U, [false: T]: U, [true]: U};
// CHECK-SAME: "id":{"type":"Identifier","name":"true"}
// CHECK-SAME: "id":{"type":"Identifier","name":"false"}
// CHECK-SAME: "id":null,"key":{"type":"BooleanLiteralTypeAnnotation"
type V = (x: T) => true is U;
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"true"}
type X = (x: T) => false is U;
// CHECK-SAME: {"type":"TypePredicate","parameterName":{"type":"Identifier","name":"false"}

// This is the type `is`, because of the new line.
type W = () => keyof
is;
// CHECK-SAME: {"type":"KeyofTypeAnnotation","argument":{"type":"GenericTypeAnnotation","id":{"type":"Identifier","name":"is"}
