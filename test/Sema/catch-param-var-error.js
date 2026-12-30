/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// A `var` with the name of a simple catch parameter doesn't conflict with it,
// but still conflicts with the scopes outside of the catch and inside of it.

function outerLet() {
  {
    let a;
    try {
    } catch (a) {
      try {
      } catch (a) {
        var a;
      }
    }
  }
}

function outerFunction() {
  {
    function b() {}
    try {
    } catch (b) {
      var b;
    }
  }
}

function innerFunction() {
  try {
  } catch (c) {
    {
      function c() {}
      var c;
    }
  }
}

function innerLet() {
  try {
  } catch (d) {
    {
      let d;
      var d;
    }
  }
}

function outerPattern() {
  try {
  } catch ({e}) {
    try {
    } catch (e) {
      var e;
    }
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}catch-param-var-error.js:20:13: error: Identifier 'a' is already declared
// CHECK-NEXT:        var a;
// CHECK-NEXT:            ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:15:9: note: previous declaration
// CHECK-NEXT:    let a;
// CHECK-NEXT:        ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:31:11: error: Identifier 'b' is already declared
// CHECK-NEXT:      var b;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:28:14: note: previous declaration
// CHECK-NEXT:    function b() {}
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:41:11: error: Identifier 'c' is already declared
// CHECK-NEXT:      var c;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:40:16: note: previous declaration
// CHECK-NEXT:      function c() {}
// CHECK-NEXT:               ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:51:11: error: Identifier 'd' is already declared
// CHECK-NEXT:      var d;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:50:11: note: previous declaration
// CHECK-NEXT:      let d;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:61:11: error: Identifier 'e' is already declared
// CHECK-NEXT:      var e;
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}catch-param-var-error.js:58:13: note: previous declaration
// CHECK-NEXT:  } catch ({e}) {
// CHECK-NEXT:            ^
// CHECK-NEXT:Emitted 5 errors. exiting.
