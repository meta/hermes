/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// In the first block, the function conflicts with the other declaration. The
// function in the second block is promoted, which used to hide some of these
// conflicts (`a`, `c` and `d`).

function functionLet() {
  {
    function a() {}
    let a;
  }
  {
    function a() {}
  }
}

function letFunction() {
  {
    let b;
    function b() {}
  }
  {
    function b() {}
  }
}

function functionClass() {
  switch (1) {
    case 1:
      function c() {}
    case 2:
      class c {}
  }
  {
    function c() {}
  }
}

function functionVar() {
  {
    function e() {}
    {
      var e;
    }
  }
  {
    function e() {}
  }
}

// In global scope.
{
  function d() {}
  const d = 1;
}
{
  function d() {}
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}promoted-func-redeclaration-error.js:17:9: error: Identifier 'a' is already declared
// CHECK-NEXT:    let a;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:16:14: note: previous declaration
// CHECK-NEXT:    function a() {}
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:27:14: error: Identifier 'b' is already declared
// CHECK-NEXT:    function b() {}
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:26:9: note: previous declaration
// CHECK-NEXT:    let b;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:39:13: error: Identifier 'c' is already declared
// CHECK-NEXT:      class c {}
// CHECK-NEXT:            ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:37:16: note: previous declaration
// CHECK-NEXT:      function c() {}
// CHECK-NEXT:               ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:50:11: error: Identifier 'e' is already declared
// CHECK-NEXT:      var e;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:48:14: note: previous declaration
// CHECK-NEXT:    function e() {}
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:61:9: error: Identifier 'd' is already declared
// CHECK-NEXT:  const d = 1;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}promoted-func-redeclaration-error.js:60:12: note: previous declaration
// CHECK-NEXT:  function d() {}
// CHECK-NEXT:           ^
// CHECK-NEXT:Emitted 5 errors. exiting.
