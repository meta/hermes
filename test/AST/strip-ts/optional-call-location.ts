/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes --transform-ts %s 2>&1) | %FileCheck %s
// RUN: (! %hermes -parse-flow %s 2>&1) | %FileCheck %s

// The location of a call is that of the parenthesis, also with type arguments.
var f = 1;
f?.<number>(1);
// CHECK: at global ({{.*}}optional-call-location.ts:[[@LINE-1]]:12)
