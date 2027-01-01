/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'class A { static #p = 1; static {} @d #q; #r }' | %hermesc -dump-ast -dump-source-location=range -pretty=0 - | %FileCheck %s

// RUN: printf 'class A { get #x() {} static async *#y() {} }' | %hermesc -dump-ast -dump-source-location=range -pretty=0 - | %FileCheck %s --check-prefix=NAME

// The location of a private name doesn't include what is before it.
// NAME: {"type":"PrivateName","id":{"type":"Identifier","name":"x","range":[14,16]},"range":[14,16]}
// NAME-SAME: {"type":"PrivateName","id":{"type":"Identifier","name":"y","range":[36,38]},"range":[36,38]}

// The location of a member includes its modifiers and decorators.
// CHECK: {"type":"ClassPrivateProperty","key":{"type":"Identifier","name":"p","range":[17,19]}
// CHECK-SAME: "range":[10,24]},{"type":"StaticBlock","body":[],"range":[25,34]}
// CHECK-SAME: {"type":"ClassPrivateProperty","key":{"type":"Identifier","name":"q","range":[38,40]}
// CHECK-SAME: "range":[35,41]}
// CHECK-SAME: {"type":"ClassPrivateProperty","key":{"type":"Identifier","name":"r","range":[42,44]}
// CHECK-SAME: "range":[42,44]}
