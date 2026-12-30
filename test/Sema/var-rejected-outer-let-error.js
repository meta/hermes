/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Each `var` is rejected because of its name. It doesn't conflict with the `let`
// outside of the function, so there must not be a second error.

{
  let eval;
  function f() {
    'use strict';
    {
      var eval;
    }
  }
}

{
  let arguments;
  () => {
    'use strict';
    for (;;) var arguments;
  };
}

// `y` conflicts with the `let` in the same function. `x` doesn't conflict with
// the `let` outside of it.
{
  let x;
  () => {
    {
      let y;
      {
        var x, y;
      }
    }
  };
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}var-rejected-outer-let-error.js:18:11: error: cannot declare 'eval' in strict mode
// CHECK-NEXT:      var eval;
// CHECK-NEXT:          ^~~~
// CHECK-NEXT:{{.*}}var-rejected-outer-let-error.js:27:18: error: cannot declare 'arguments' in strict mode
// CHECK-NEXT:    for (;;) var arguments;
// CHECK-NEXT:                 ^~~~~~~~~
// CHECK-NEXT:{{.*}}var-rejected-outer-let-error.js:39:16: error: Identifier 'y' is already declared
// CHECK-NEXT:        var x, y;
// CHECK-NEXT:               ^
// CHECK-NEXT:{{.*}}var-rejected-outer-let-error.js:37:11: note: previous declaration
// CHECK-NEXT:      let y;
// CHECK-NEXT:          ^
// CHECK-NEXT:Emitted 3 errors. exiting.
