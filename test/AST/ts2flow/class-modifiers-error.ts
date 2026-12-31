/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -fno-std-globals -typed -parse-ts -dump-transpiled-ast -script %s 2>&1) | %FileCheck %s

abstract class A {
  abstract x: number;
// CHECK: :[[@LINE-1]]:3: error: ts2flow: accessibility, readonly, abstract and accessor modifiers are not supported yet.
  accessor y: number = 1;
// CHECK: :[[@LINE-1]]:3: error: ts2flow: accessibility, readonly, abstract and accessor modifiers are not supported yet.
}
