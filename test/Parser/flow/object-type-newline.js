/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -Xparse-component-syntax -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: (! echo 'type A = {a: B c: D};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ERROR
// RUN: (! printf 'type A = B extends infer C\nextends D ? E : F;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=INFER
// RUN: (! echo 'type A = {a: B' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=END

// The members of an object type can be separated by a new line.
type A = {
  a: B
  [c: D]: E
  <T>(f: G): H
  i(): j
  is(k: L): M
  ...N
};
// CHECK: {"type":"TypeAlias","id":{"type":"Identifier","name":"A"},"typeParameters":null,"right":{"type":"ObjectTypeAnnotation"
// CHECK-SAME: "key":{"type":"Identifier","name":"a"}
// CHECK-SAME: "key":{"type":"Identifier","name":"i"}
// CHECK-SAME: "key":{"type":"Identifier","name":"is"}
// CHECK-SAME: {"type":"ObjectTypeSpreadProperty"
// CHECK-SAME: "indexers":[{"type":"ObjectTypeIndexer"
// CHECK-SAME: "callProperties":[{"type":"ObjectTypeCallProperty"
interface B {
  a: B
  | C
  b: D
  extends: E
}
// CHECK-SAME: "key":{"type":"Identifier","name":"a"},"value":{"type":"UnionTypeAnnotation"
// CHECK-SAME: "key":{"type":"Identifier","name":"b"}
// CHECK-SAME: "key":{"type":"Identifier","name":"extends"}

declare class C {
  a: component()
  renders: B
}
// CHECK-SAME: "key":{"type":"Identifier","name":"a"},"value":{"type":"ComponentTypeAnnotation"
// CHECK-SAME: "key":{"type":"Identifier","name":"renders"}
type D = {|
  a: B
  c: D
|};
// CHECK-SAME: "key":{"type":"Identifier","name":"a"}
// CHECK-SAME: "key":{"type":"Identifier","name":"c"}

// ERROR: :1:16: error: ',', ';', '}' or '|}' expected after property
// END: :2:1: error: ',', ';', '}' or '|}' expected after property
// INFER: :2:1: error: '?' expected in conditional type
