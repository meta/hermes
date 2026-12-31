/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'type A = [B\n?];' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TUPLE --match-full-lines

// The first list belongs to the import type, and there can't be another one.
type A = typeof import("a")<B><C>;
// CHECK: {{.*}}type-end-error.ts:12:31: error: ';' expected
// CHECK-NEXT: type A = typeof import("a")<B><C>;
// CHECK-NEXT:                               ^
// CHECK-NEXT: Emitted 1 errors. exiting.

// A `?` on a new line doesn't belong to the type.
// TUPLE: {{.*}}:2:1: error: ']' expected at end of tuple type annotation
