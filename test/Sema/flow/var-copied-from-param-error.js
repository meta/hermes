/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -typed -dump-sema %s 2>&1) | %FileCheck --match-full-lines %s

// With parameter expressions, a var starts with the value of the parameter of
// the same name, so its type must allow that value, as for an initializer.
// Without them, a function with the name of a parameter must have its type.

'use strict';

(function () {
  function ok(a: number = 1, b: any = 2, c: number = 3, d: ?number = 4): void {
    var a: ?number = 4;
    var b: string = 'b';
    var c: number;
    var d: number;
  }

  // The variable starts with the function, and not with the parameter.
  function hoisted(a: number = 1): string {
    function a(): string { return 'a'; }
    return a();
  }

  // Without parameter expressions, the function replaces the parameter.
  function replaced(a: any, b: mixed, c: () => number, d: ?(() => number)): void {
    function a(): void {}
    function b(): void {}
    function c(): number { return 1; }
    function d(): number { return 1; }
  }

  function computed({['x']: a}: any): void {
    var a: number;
  }

  function wrong(a: string = 'a', b: ?number = 1): void {
    var a: number = 5;
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:9: error: ft: variable 'a' of type number cannot start with the value of the parameter of type string
    var b: string;
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:9: error: ft: variable 'b' of type string cannot start with the value of the parameter of type {{.*}}
  }

  function wrongReplaced(a: number, {b}: {b: number}, c: () => void, d: any): void {
    function a(): void {}
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:14: error: ft: function 'a' of type {{.*}} cannot replace the parameter of type number
    function b(): void {}
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:14: error: ft: function 'b' of type {{.*}} cannot replace the parameter of type number
    function c(x: number): number { return x; }
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:14: error: ft: function 'c' of type {{.*}} cannot replace the parameter of type {{.*}}
    function d<T>(x: T): T { return x; }
// CHECK:{{.*}}var-copied-from-param-error.js:[[@LINE-1]]:14: error: ft: generic function 'd' cannot have the name of a parameter
  }
})();
// CHECK:Emitted 6 errors. exiting.
