/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -dump-sema %s | %FileCheck %s

// E is reached twice, through D's two fields, with no cycle. So D reaches no
// cycle and sorts as a non-looping arm, by its first field name, before
// {+y: string}. A looping D would be listed after it.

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
