/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// A comma is only allowed inside the braces.
type A = import("a", {with: {b: "c"},});
type B = import("a", {with: {b: "c"}},);
// CHECK: {{.*}}import-type-comma-error.ts:[[@LINE-1]]:38: error: ')' expected in import type
