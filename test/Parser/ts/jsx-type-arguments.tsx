/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -parse-jsx -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: %hermesc -transform-ts -parse-jsx -dump-transformed-ast -pretty=0 %s | %FileCheck %s --check-prefix=STRIP --implicit-check-not=typeArguments
// RUN: %shermes -fno-std-globals -typed -parse-ts -parse-jsx -dump-transpiled-ast -script %s | %FileCheck %s --check-prefix=FLOW

// The type arguments of an element are TypeScript types.
<A<B[]> c-d="e"/>;
<A.B<C, D<E>>></A.B>;
<A<<T>() => T>/>;

// CHECK: "typeArguments":{"type":"TSTypeParameterInstantiation","params":[{"type":"TSArrayType"
// CHECK-SAME: "typeArguments":{"type":"TSTypeParameterInstantiation","params":[{"type":"TSTypeReference"
// CHECK-SAME: "typeArguments":{"type":"TSTypeParameterInstantiation","params":[{"type":"TSFunctionType"

// STRIP: "type":"JSXOpeningElement"
// STRIP-SAME: "name":{"type":"JSXIdentifier","name":"c-d"}
// STRIP-SAME: "type":"JSXOpeningElement"

// FLOW:      "typeArguments": {
// FLOW-NEXT:   "type": "TypeParameterInstantiation",
// FLOW-NEXT:   "params": [
// FLOW-NEXT:     {
// FLOW-NEXT:       "type": "ArrayTypeAnnotation",
