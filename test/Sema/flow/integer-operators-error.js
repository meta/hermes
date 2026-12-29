/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -Werror -typed -dump-sema -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

'use strict';

// Operations whose result is not in the range of the integer type of the place.

function arithmetic(i: i32, u: u32, n: number): void {
  i = i + u;
  i = i + 2147483648;
  i = i + 0.5;
  i = i + n;
  i = i / 2;
  i = i % 7;
  i = +i;
  u = u + -1;
  u = u - i;
  u = -u;
  u = u % 0;
  u = u % u;
}

function bitOperations(i: i32, u: u32, n: number, a: any): void {
  i = i >>> 0;
  i = n >>> 0;
  i = n >>> 32;
  i = n >>> i;
  u = u | 1;
  u = u & u;
  u = n & -1;
  u = n & 2147483648;
  u = n & 0.5;
  u = n | 1;
  u = u << 1;
  u = u >> 1;
  u = ~u;
  u = ~n;
  u = a & n;
}

// A union of literals counts as one only if all of them are in the range.
function literalUnions(
  c: boolean,
  i: i32,
  u: u32,
  n: number,
  oneOrHalf: 1 | 0.5,
  oneOrString: 1 | 'a',
  oneOrNull: 1 | null,
): void {
  i += c ? 1 : 2147483648;
  i += oneOrHalf;
  u += c ? 1 : -1;
  u %= c ? 1 : 2;
  u &= c ? 1 : -1;
  i = n >>> (c ? 1 : 0);
  i >>>= c ? 32 : 1;
  i += oneOrString;
  i += oneOrNull;
  u === (c ? 1 : -1);
}

// The type of a comma is that of its last operand.
function comma(i: i32, u: u32, n: number): void {
  i = (i, u);
  i = (n | 0, n);
  u = (n, n | 0);
}

// Only a type with an integer type gets through a comma.
function otherComma(n: number): void {
  let x1: ('a' | 'b')[] = (n, ['a']);
}

function compound(i: i32, u: u32, n: number, b: bigint): void {
  i += u;
  i += 0.5;
  i += n;
  i /= 2;
  i %= 2;
  i **= 2;
  i >>>= 0;
  i >>>= i;
  u -= i;
  u += -1;
  u |= 1;
  u &= u;
  u ^= 1;
  u <<= 1;
  u >>= 1;
  u %= u;
  i |= b;
}

// A union with an integer type has no operators, like one with number.
function unions(o: ?i32, s: u32 | string, b: i32 | bigint): void {
  o + 1;
  s | 0;
  -o;
  ~s;
  o++;
  --s;
  b++;
  o += 1;
}

// Types that neither contain each other nor are both integer types.
function comparisons(
  i: i32,
  u: u32,
  o: ?i32,
  oneOrHalf: 1 | 0.5,
  x: {+f: i32},
  y: {+f: 5},
): void {
  i === 0.5;
  oneOrHalf === i;
  i === 2147483648;
  u !== -1;
  o === u;
  i === 'a';
  x === y;
  i == u;
  i == 5;
  u != 5;
}

// A computed key must have the type of the indexer, without a check.
function keys(half: 0.5, n: number, a: any, nullable: ?i32): void {
  let k1: {[i32]: string} = {[half]: 'a'};
  let k2: {[u32]: string} = {[n]: 'a'};
  let k3: {[u32]: string} = {[-1]: 'a'};
  let k4: {[i32]: string} = {[a]: 'a'};
  let k5: {[i32]: string} = {[nullable]: 'a'};
}

// A key only gets the type of the indexer if its value always fits.
function expectedKeys(
  n: number,
  i32Keys: {[i32]: string},
  u32Keys: ?{[u32]: string},
): void {
  i32Keys[n];
  i32Keys[n >>> 0];
  i32Keys[n | 0, n];
  u32Keys[n | 0] = 'a';
  let k1: {[u32]: string} = {[n | 0]: 'a'};
}

function nullableLiterals(x: ?(1 | -1), y: ?(1 | 0.5), z: ?('a' | 1)): void {
  let u: u32 = x;
  let i: i32 = y;
  let j: i32 = z;
}

class Overloaded {
  @Hermes.final @Hermes.overload
  m(x: u32): void {}
  @Hermes.final @Hermes.overload
  m(x: string): void {}
}
new Overloaded().m(((1: any): i32) >>> 1);

// The element that an optional chain reads with an i32 is known.
function optional(tuples: [number][], i: i32): void {
  tuples?.[i]?.length;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}integer-operators-error.js:15:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i + u;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:16:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i + 2147483648;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:17:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i + 0.5;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:18:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i + n;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:19:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i / 2;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:20:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = i % 7;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:21:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = +i;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:22:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = u + -1;
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:23:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = u - i;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:24:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = -u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:25:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = u % 0;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:26:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = u % u;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:30:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i = i >>> 0;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:31:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = n >>> 0;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:32:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = n >>> 32;
// CHECK-NEXT:  ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:33:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i = n >>> i;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:34:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u = u | 1;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:35:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u = u & u;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:36:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = n & -1;
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:37:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = n & 2147483648;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:38:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = n & 0.5;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:39:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = n | 1;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:40:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u = u << 1;
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:41:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u = u >> 1;
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:42:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u = ~u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:43:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = ~n;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:44:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = a & n;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:57:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i += c ? 1 : 2147483648;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:58:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i += oneOrHalf;
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:59:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u += c ? 1 : -1;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:60:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u %= c ? 1 : 2;
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:61:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u &= c ? 1 : -1;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:62:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = n >>> (c ? 1 : 0);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:63:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i >>>= c ? 32 : 1;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:64:3: error: ft: incompatible binary operation: += cannot be applied to i32 and union
// CHECK-NEXT:  i += oneOrString;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:65:3: error: ft: incompatible binary operation: += cannot be applied to i32 and union
// CHECK-NEXT:  i += oneOrNull;
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:66:3: error: ft: === cannot be applied to u32 and (-1 | 1)
// CHECK-NEXT:  u === (c ? 1 : -1);
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:71:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i = (i, u);
// CHECK-NEXT:  ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:72:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i = (n | 0, n);
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:73:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u = (n, n | 0);
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:78:7: error: ft: incompatible initialization type: cannot assign class Array<string> to class Array<("a" | "b")>
// CHECK-NEXT:  let x1: ('a' | 'b')[] = (n, ['a']);
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:82:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i += u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:83:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i += 0.5;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:84:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i += n;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:85:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i /= 2;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:86:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i %= 2;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:87:3: error: ft: incompatible assignment type: cannot implicitly cast from number to i32
// CHECK-NEXT:  i **= 2;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:88:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i >>>= 0;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:89:3: error: ft: incompatible assignment type: cannot implicitly cast from u32 to i32
// CHECK-NEXT:  i >>>= i;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:90:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u -= i;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:91:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u += -1;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:92:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u |= 1;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:93:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u &= u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:94:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u ^= 1;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:95:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u <<= 1;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:96:3: error: ft: incompatible assignment type: cannot implicitly cast from i32 to u32
// CHECK-NEXT:  u >>= 1;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:97:3: error: ft: incompatible assignment type: cannot implicitly cast from number to u32
// CHECK-NEXT:  u %= u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:98:3: error: ft: incompatible binary operation: |= cannot be applied to i32 and bigint
// CHECK-NEXT:  i |= b;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:103:3: error: ft: incompatible binary operation: + cannot be applied to (void | null | i32) and 1
// CHECK-NEXT:  o + 1;
// CHECK-NEXT:  ^~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:104:3: error: ft: incompatible binary operation: | cannot be applied to (string | u32) and 0
// CHECK-NEXT:  s | 0;
// CHECK-NEXT:  ^~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:105:3: error: ft: incompatible unary operation: - cannot be applied to union
// CHECK-NEXT:  -o;
// CHECK-NEXT:  ^~
// CHECK-NEXT:{{.*}}integer-operators-error.js:106:3: error: ft: incompatible unary operation: ~ cannot be applied to union
// CHECK-NEXT:  ~s;
// CHECK-NEXT:  ^~
// CHECK-NEXT:{{.*}}integer-operators-error.js:107:3: error: ft: update expression must be number or bigint
// CHECK-NEXT:  o++;
// CHECK-NEXT:  ^~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:108:3: error: ft: update expression must be number or bigint
// CHECK-NEXT:  --s;
// CHECK-NEXT:  ^~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:109:3: error: ft: update expression must be number or bigint
// CHECK-NEXT:  b++;
// CHECK-NEXT:  ^~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:110:3: error: ft: incompatible binary operation: += cannot be applied to union and number literal
// CHECK-NEXT:  o += 1;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:122:3: error: ft: === cannot be applied to i32 and 0.5
// CHECK-NEXT:  i === 0.5;
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:123:3: error: ft: === cannot be applied to (0.5 | 1) and i32
// CHECK-NEXT:  oneOrHalf === i;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:124:3: error: ft: === cannot be applied to i32 and 2147483648
// CHECK-NEXT:  i === 2147483648;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:125:3: error: ft: !== cannot be applied to u32 and -1
// CHECK-NEXT:  u !== -1;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:126:3: error: ft: === cannot be applied to (void | null | i32) and u32
// CHECK-NEXT:  o === u;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:127:3: error: ft: === cannot be applied to i32 and "a"
// CHECK-NEXT:  i === 'a';
// CHECK-NEXT:  ^~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:128:3: error: ft: === cannot be applied to object and object
// CHECK-NEXT:  x === y;
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:129:3: error: ft: == cannot be applied to i32 and u32 (use === / !== for general comparisons)
// CHECK-NEXT:  i == u;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:130:3: error: ft: == cannot be applied to i32 and 5 (use === / !== for general comparisons)
// CHECK-NEXT:  i == 5;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:131:3: error: ft: != cannot be applied to u32 and 5 (use === / !== for general comparisons)
// CHECK-NEXT:  u != 5;
// CHECK-NEXT:  ^~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:136:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k1: {[i32]: string} = {[half]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:136:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k1: {[i32]: string} = {[half]: 'a'};
// CHECK-NEXT:                              ^~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:137:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k2: {[u32]: string} = {[n]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:137:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k2: {[u32]: string} = {[n]: 'a'};
// CHECK-NEXT:                              ^
// CHECK-NEXT:{{.*}}integer-operators-error.js:138:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k3: {[u32]: string} = {[-1]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:138:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k3: {[u32]: string} = {[-1]: 'a'};
// CHECK-NEXT:                              ^~
// CHECK-NEXT:{{.*}}integer-operators-error.js:139:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k4: {[i32]: string} = {[a]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:139:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k4: {[i32]: string} = {[a]: 'a'};
// CHECK-NEXT:                              ^
// CHECK-NEXT:{{.*}}integer-operators-error.js:140:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k5: {[i32]: string} = {[nullable]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:140:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k5: {[i32]: string} = {[nullable]: 'a'};
// CHECK-NEXT:                              ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:149:11: error: ft: object index type number incompatible with index signature i32
// CHECK-NEXT:  i32Keys[n];
// CHECK-NEXT:          ^
// CHECK-NEXT:{{.*}}integer-operators-error.js:150:11: error: ft: object index type number incompatible with index signature i32
// CHECK-NEXT:  i32Keys[n >>> 0];
// CHECK-NEXT:          ^~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:151:11: error: ft: object index type number incompatible with index signature i32
// CHECK-NEXT:  i32Keys[n | 0, n];
// CHECK-NEXT:          ^~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:152:11: error: ft: object index type number incompatible with index signature u32
// CHECK-NEXT:  u32Keys[n | 0] = 'a';
// CHECK-NEXT:          ^~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:153:7: error: ft: incompatible initialization type: cannot assign object to object
// CHECK-NEXT:  let k1: {[u32]: string} = {[n | 0]: 'a'};
// CHECK-NEXT:      ^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:153:31: error: ft: incompatible computed property key type
// CHECK-NEXT:  let k1: {[u32]: string} = {[n | 0]: 'a'};
// CHECK-NEXT:                              ^~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:157:7: error: ft: incompatible initialization type: cannot assign (void | null | -1 | 1) to u32
// CHECK-NEXT:  let u: u32 = x;
// CHECK-NEXT:      ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:158:7: error: ft: incompatible initialization type: cannot assign (void | null | 0.5 | 1) to i32
// CHECK-NEXT:  let i: i32 = y;
// CHECK-NEXT:      ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:159:7: error: ft: incompatible initialization type: cannot assign (void | null | "a" | 1) to i32
// CHECK-NEXT:  let j: i32 = z;
// CHECK-NEXT:      ^~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:168:1: error: ft: no matching overload for call
// CHECK-NEXT:new Overloaded().m(((1: any): i32) >>> 1);
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:172:3: error: ft: optional member expression not implemented
// CHECK-NEXT:  tuples?.[i]?.length;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:172:3: error: ft: optional member expression not implemented
// CHECK-NEXT:  tuples?.[i]?.length;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}integer-operators-error.js:172:16: error: ft: property length is not stored on the object, optional access not supported
// CHECK-NEXT:  tuples?.[i]?.length;
// CHECK-NEXT:               ^~~~~~
// CHECK-NEXT:Emitted 99 errors. exiting.
