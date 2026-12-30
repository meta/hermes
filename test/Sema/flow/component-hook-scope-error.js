/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-flow -Xparse-component-syntax -Xcompile=false -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Redeclarations in components and hooks are the same errors as in functions.

hook useH(p) {
  let p;
  let x;
  {
    var x;
  }
}

component C(p: number) {
  let p;
  let x;
  {
    var x;
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}component-hook-scope-error.js:13:7: error: Identifier 'p' is already declared
// CHECK-NEXT:  let p;
// CHECK-NEXT:      ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:12:11: note: previous declaration
// CHECK-NEXT:hook useH(p) {
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:16:9: error: Identifier 'x' is already declared
// CHECK-NEXT:    var x;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:14:7: note: previous declaration
// CHECK-NEXT:  let x;
// CHECK-NEXT:      ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:21:7: error: Identifier 'p' is already declared
// CHECK-NEXT:  let p;
// CHECK-NEXT:      ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:20:13: note: previous declaration
// CHECK-NEXT:component C(p: number) {
// CHECK-NEXT:            ^~~~~~~~~
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:24:9: error: Identifier 'x' is already declared
// CHECK-NEXT:    var x;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}component-hook-scope-error.js:22:7: note: previous declaration
// CHECK-NEXT:  let x;
// CHECK-NEXT:      ^
// CHECK-NEXT:Emitted 4 errors. exiting.
