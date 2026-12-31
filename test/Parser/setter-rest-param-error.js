/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf 'class A { set x(@d ...v) {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECORATED
// RUN: (! printf 'declare class A { set x(...v); }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECLARE

class A {
  // Only the pattern has a rest element.
  set a([...v]) {}

  set b(...v) {}
// CHECK: {{.*}}:[[@LINE-1]]:9: error: the parameter of a setter can't be a rest parameter
// CHECK-NEXT:   set b(...v) {}
// CHECK-NEXT:         ^~~~

  static set #c(...[v]) {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:17: error: the parameter of a setter can't be a rest parameter
// CHECK-NEXT:   static set #c(...[v]) {}
// CHECK-NEXT:                 ^~~~~~

  // This is a method.
  set(...v) {}
}
// CHECK-NEXT: Emitted 2 errors. exiting.

// DECORATED: :1:20: error: the parameter of a setter can't be a rest parameter
// DECLARE: :1:25: error: the parameter of a setter can't be a rest parameter
