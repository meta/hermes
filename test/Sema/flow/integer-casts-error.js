/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// Explicit casts to the integer types i32 and u32.

type StringOrU32 = string | u32;

// A number can be cast to an integer type, and one integer type to the other.
// So can a union, if each of its parts flows into the target or is a number.
function accepted(
  i: i32,
  u: u32,
  n: number,
  a: any,
  nullable: ?number,
  numberOrString: number | string,
  oneOrTwo: 1 | 2,
): void {
  (n: i32);
  n as u32;
  (i: u32);
  u as i32;
  (a: i32);
  (5: i32);
  (oneOrTwo: u32);
  (i: number);
  (n: ?i32);
  (n: StringOrU32);
  (nullable: ?u32);
  (numberOrString: StringOrU32);
  (i + u: i32);
  (n | 0: u32);
  (i >>> 0: i32);
}

function rejected(
  i: i32,
  n: number,
  nullable: ?number,
  numberOrString: number | string,
  nullableI32: ?i32,
  half: 0.5,
  ints: i32[],
  numbers: number[],
): void {
  ('a': i32);
  (true: u32);
  (nullable: i32);
  (numberOrString: i32);
  (numberOrString: ?i32);
  (nullableI32: i32);
  (nullableI32: ?u32);
  (i: ?u32);
  (i: StringOrU32);
  (half: i32);
  (-1: u32);
  (4294967296: ?u32);
  (n: 5);
  (numbers: i32[]);
  (ints: number[]);
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}integer-casts-error.js:54:3: error: ft: cast from incompatible type
// CHECK-NEXT:  ('a': i32);
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:55:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (true: u32);
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:56:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (nullable: i32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:57:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (numberOrString: i32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:58:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (numberOrString: ?i32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:59:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (nullableI32: i32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:60:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (nullableI32: ?u32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:61:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (i: ?u32);
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:62:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (i: StringOrU32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:63:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (half: i32);
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:64:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (-1: u32);
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:65:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (4294967296: ?u32);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:66:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (n: 5);
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:67:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (numbers: i32[]);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-casts-error.js:68:3: error: ft: cast from incompatible type
// CHECK-NEXT:  (ints: number[]);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 15 errors. exiting.
