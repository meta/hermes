/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// What does not flow into the integer types i32 and u32, or out of them.

function numbers(n: number, i: i32, u: u32): void {
  let x1: i32 = n;
  let x2: i32 = u;
  let x3: u32 = i;
  let x4: 5 = i;
  let x5: ?u32 = i;
}

function literals(): void {
  let x1: i32 = 2147483648;
  let x2: i32 = -2147483649;
  let x3: i32 = 0.5;
  let x4: u32 = -1;
  let x5: u32 = 4294967296;
  let x6: ?u32 = -1;
  let x7: i32 = 'a';
  let x8: i32 = true;
}

// A type inside another one is invariant, and a literal in a type needs a cast,
// which can only be done for the whole value.
function nested(
  ints: i32[],
  numbers: number[],
  five: {+x: 5},
  fives: Array<5>,
  field: {x: i32},
): void {
  let x1: number[] = ints;
  let x2: i32[] = numbers;
  let x3: {+x: i32} = five;
  let x4: {x: number} = field;
  let x5: i32[] = [...fives];
  for (let x6: i32 of [1, 2]) {}
}

// Without a cast, a literal next to an i32 is a number.
function objectLiterals(i: i32, key: string): void {
  let x1 = {['a']: i, ['b']: 5};
  let x2: {[string]: i32} = x1;
  let x3 = {[i]: 'a', [5]: 'b'};
  let x4: {[i32]: string} = x3;
  let x5: {[string]: i32} | null = {[key]: i, [key]: i};
  let x6: {[string]: i32} | null = {[key]: i, [key]: -0};
}

function explicitThis(n: number, i: i32, u: u32): void {
  function f(this: i32): void {}
  f.call(n);
  f.call(u);
  f.call(0.5);
  $SHBuiltin.call(f, 2147483648);
}

// With parameter expressions, a var starts with the value of the parameter.
function vars(a: i32, b: any, c: ?i32, d: number, e: u32, f: i32 = 1): void {
  var a: number;
  var b: i32;
  var c: i32;
  var d: i32;
  var e: i32;
}

// They are no C types.
function native(): void {
  const f = $SHBuiltin.extern_c({}, function f(x: i32): c_int { throw 0; });
}

function typeArguments(): void {
  let x: i32<number>;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}integer-types-error.js:15:7: error: ft: incompatible initialization type: cannot assign number to i32
// CHECK-NEXT:  let x1: i32 = n;
// CHECK-NEXT:      ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:16:7: error: ft: incompatible initialization type: cannot assign u32 to i32
// CHECK-NEXT:  let x2: i32 = u;
// CHECK-NEXT:      ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:17:7: error: ft: incompatible initialization type: cannot assign i32 to u32
// CHECK-NEXT:  let x3: u32 = i;
// CHECK-NEXT:      ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:18:7: error: ft: incompatible initialization type: cannot assign i32 to 5
// CHECK-NEXT:  let x4: 5 = i;
// CHECK-NEXT:      ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:19:7: error: ft: incompatible initialization type: cannot assign i32 to (void | null | u32)
// CHECK-NEXT:  let x5: ?u32 = i;
// CHECK-NEXT:      ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:23:7: error: ft: incompatible initialization type: cannot assign 2147483648 to i32
// CHECK-NEXT:  let x1: i32 = 2147483648;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:24:7: error: ft: incompatible initialization type: cannot assign -2147483649 to i32
// CHECK-NEXT:  let x2: i32 = -2147483649;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:25:7: error: ft: incompatible initialization type: cannot assign 0.5 to i32
// CHECK-NEXT:  let x3: i32 = 0.5;
// CHECK-NEXT:      ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:26:7: error: ft: incompatible initialization type: cannot assign -1 to u32
// CHECK-NEXT:  let x4: u32 = -1;
// CHECK-NEXT:      ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:27:7: error: ft: incompatible initialization type: cannot assign 4294967296 to u32
// CHECK-NEXT:  let x5: u32 = 4294967296;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:28:7: error: ft: incompatible initialization type: cannot assign -1 to (void | null | u32)
// CHECK-NEXT:  let x6: ?u32 = -1;
// CHECK-NEXT:      ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:29:7: error: ft: incompatible initialization type: cannot assign "a" to i32
// CHECK-NEXT:  let x7: i32 = 'a';
// CHECK-NEXT:      ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:30:7: error: ft: incompatible initialization type: cannot assign true to i32
// CHECK-NEXT:  let x8: i32 = true;
// CHECK-NEXT:      ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:42:7: error: ft: incompatible initialization type: cannot assign class Array<i32> to class Array<number>
// CHECK-NEXT:  let x1: number[] = ints;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:43:7: error: ft: incompatible initialization type: cannot assign class Array<number> to class Array<i32>
// CHECK-NEXT:  let x2: i32[] = numbers;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:44:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let x3: {+x: i32} = five;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:45:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let x4: {x: number} = field;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:46:20: error: ft: spread element with checked cast not supported
// CHECK-NEXT:  let x5: i32[] = [...fives];
// CHECK-NEXT:                   ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:47:12: error: ft: incompatible for-of element type: cannot implicitly cast from number to i32
// CHECK-NEXT:  for (let x6: i32 of [1, 2]) {}
// CHECK-NEXT:           ^~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:53:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let x2: {[string]: i32} = x1;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:55:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let x4: {[i32]: string} = x3;
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:57:7: error: ft: incompatible initialization type: cannot assign object to (null | object)
// CHECK-NEXT:  let x6: {[string]: i32} | null = {[key]: i, [key]: -0};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:62:10: error: ft: 'this' type mismatch
// CHECK-NEXT:  f.call(n);
// CHECK-NEXT:         ^
// CHECK-NEXT:{{.*}}integer-types-error.js:63:10: error: ft: 'this' type mismatch
// CHECK-NEXT:  f.call(u);
// CHECK-NEXT:         ^
// CHECK-NEXT:{{.*}}integer-types-error.js:64:10: error: ft: 'this' type mismatch
// CHECK-NEXT:  f.call(0.5);
// CHECK-NEXT:         ^~~
// CHECK-NEXT:{{.*}}integer-types-error.js:65:22: error: ft: 'this' type mismatch
// CHECK-NEXT:  $SHBuiltin.call(f, 2147483648);
// CHECK-NEXT:                     ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:73:7: error: ft: variable 'd' of type i32 cannot start with the value of the parameter of type number
// CHECK-NEXT:  var d: i32;
// CHECK-NEXT:      ^~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:74:7: error: ft: variable 'e' of type i32 cannot start with the value of the parameter of type u32
// CHECK-NEXT:  var e: i32;
// CHECK-NEXT:      ^~~~~~
// CHECK-NEXT:{{.*}}integer-types-error.js:79:51: error: ft: 'i32' is not a native type
// CHECK-NEXT:  const f = $SHBuiltin.extern_c({}, function f(x: i32): c_int { throw 0; });
// CHECK-NEXT:                                                  ^~~
// CHECK-NEXT:{{.*}}integer-types-error.js:83:13: error: ft: type 'i32' is not generic
// CHECK-NEXT:  let x: i32<number>;
// CHECK-NEXT:            ^~~~~~~~
// CHECK-NEXT:Emitted 30 errors. exiting.
