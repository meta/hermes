/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: shermes
// RUN: not %shermes -typed -parse-ts -fno-std-globals -dump-transpiled-ast -script %s 2>&1 | %FileCheck %s

let value: any = 0;

// CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: ts2flow: unsupported node conversion for TSUnionType
let a = value as number | string;

// CHECK: :[[@LINE+1]]:{{[0-9]+}}: error: ts2flow: 'as const' is unsupported
let b = [1 as const];
