/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -fno-std-globals -typed -parse-ts -dump-transpiled-ast -script %s 2>&1) | %FileCheck %s

type A = -1n;
// CHECK: :[[@LINE-1]]:10: error: ts2flow: unsupported literal type UnaryExpression
