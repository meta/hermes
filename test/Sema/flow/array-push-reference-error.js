/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -ferror-limit=0 -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// Array<T>.push is not a real method. ASTLowering replaces calls to it, and
// nothing else can use it.

class C extends Array<number> {
  constructor() {
    super();
  }
  viaSuper(): any {
    return super.push;
  }
  superTag(): any {
    return super.push`x`;
  }
}

(function (a: Array<number>, tag: any) {
  a.push(1);
  tag(a.push);
  new a.push(1);
  a.push++;
  a.push`x`;
});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}array-push-reference-error.js:18:18: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:    return super.push;
// CHECK-NEXT:                 ^~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:21:12: warning: ft: tagged template expression not supported, assuming 'any'
// CHECK-NEXT:    return super.push`x`;
// CHECK-NEXT:           ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:21:18: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:    return super.push`x`;
// CHECK-NEXT:                 ^~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:27:9: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:  tag(a.push);
// CHECK-NEXT:        ^~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:28:9: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:  new a.push(1);
// CHECK-NEXT:        ^~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:29:5: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:  a.push++;
// CHECK-NEXT:    ^~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:30:3: warning: ft: tagged template expression not supported, assuming 'any'
// CHECK-NEXT:  a.push`x`;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}array-push-reference-error.js:30:5: error: ft: method push of typed Array cannot be referenced outside a call expression
// CHECK-NEXT:  a.push`x`;
// CHECK-NEXT:    ^~~~
// CHECK-NEXT:Emitted 6 errors. exiting.
