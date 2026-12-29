/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -typed -dump-sema -w -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// A builtin is only found by calls in the scope of its declaration.

(function (enabled: boolean): void {
  if (enabled) {
    function probe(this: number): number {
      'builtin';
      return 7;
    }
    (1).probe();
  }
  (2).probe();
})(true);

(function (): void {
  function declares(): void {
    function first(this: string): string {
      'builtin';
      return this;
    }
    'a'.first();
  }
  function doesNot(): void {
    'b'.first();
  }
})();

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}builtin-scope-error.js:22:7: error: ft: unknown number property
// CHECK-NEXT:  (2).probe();
// CHECK-NEXT:      ^~~~~
// CHECK-NEXT:{{.*}}builtin-scope-error.js:34:9: error: ft: unknown string property
// CHECK-NEXT:    'b'.first();
// CHECK-NEXT:        ^~~~~
// CHECK-NEXT:Emitted 2 errors. exiting.
