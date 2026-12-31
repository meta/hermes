/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'type A = { [K in T]-: U };' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=OPTIONAL
// RUN: (! printf 'type A = { +readonly a: U };' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=READONLY

// A mapped type can't have other members.
type A = { [K in T]: U; a: V };
// CHECK: {{.*}}mapped-type-error.ts:[[@LINE-1]]:25: error: '}' expected at end of mapped type
// CHECK-NEXT: type A = { [K in T]: U; a: V };
// CHECK-NEXT:          ~~~~~~~~~~~~~~~^
// CHECK-NEXT: Emitted 1 errors. exiting.

// OPTIONAL: :1:21: error: '?' expected in mapped type
// READONLY: :1:22: error: '[' expected in mapped type
