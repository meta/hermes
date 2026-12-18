/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheck %s

// The union inside W is the only forward union, so completeForwardType
// runs from one root. It reaches E twice, through D's two fields, with no
// cycle, so E must leave the path before the second visit. Otherwise D is
// marked looping and the union lists it after the non-looping
// {+y: string}. D is non-looping and sorts first.

// CHECK: %union.{{[0-9]+}} = union(%[[D:object.[0-9]+]] |
// CHECK-SAME: %[[Y:object.[0-9]+]])
// CHECK: %[[D]] = object({
// CHECK-NEXT:   +a: %[[E:object.[0-9]+]]
// CHECK-NEXT:   +b: %[[E]]
// CHECK-NEXT: })
// CHECK: %[[Y]] = object({
// CHECK-NEXT:   +y: string
// CHECK-NEXT: })
// CHECK: %[[E]] = object({
// CHECK-NEXT:   +x: number
// CHECK-NEXT: })

type E = {+x: number};
type D = {+a: E, +b: E};
type W = {+w: D | {+y: string}};
function f(w: W): void {}
