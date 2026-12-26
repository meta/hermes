/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// A field with neither a type annotation nor an initializer has type 'any', so
// it cannot redeclare an inherited field of another type. A public static field
// cannot be redeclared at all.

class A {
  x: number;
  static s;
}

class B extends A {
  x;
}

class C extends A {
  static s;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}class-field-bare-error.js:20:3: error: ft: incompatible field type for override
// CHECK-NEXT:  x;
// CHECK-NEXT:  ^
// CHECK-NEXT:{{.*}}class-field-bare-error.js:24:10: error: ft: cannot override static field s
// CHECK-NEXT:  static s;
// CHECK-NEXT:         ^
// CHECK-NEXT:{{.*}}class-field-bare-error.js:16:10: note: ft: previous declaration of s
// CHECK-NEXT:  static s;
// CHECK-NEXT:         ^
// CHECK-NEXT:Emitted 2 errors. exiting.
