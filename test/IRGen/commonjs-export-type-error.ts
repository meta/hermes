/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -commonjs -dump-ir %s 2>&1) | %FileCheck %s

// Without -transform-ts, there is nothing to export.
export type A = B;
// CHECK: :[[@LINE-1]]:1: error: this declaration cannot be exported
