/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -parse-ts -parse-jsx -dump-ast -pretty-json %s 2>&1) | %FileCheck %s --match-full-lines

// With JSX, `<T>` is an element, so everything after it is its text, comments
// too.
// CHECK: {{.*}}:15:1: error: 'JSX text' expected in JSX child expression
// CHECK-NEXT: Emitted 1 errors. exiting.
<T>x;
