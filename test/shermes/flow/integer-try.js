/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -Og -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// Local variables of type i32 and u32, and of unions with them, that change in
// a try before a throw and are read after it. In C, raw integers are in other
// variables than JavaScript values, and those must keep their values too. The
// objects next to them move in a GC.

'use strict';

(function () {

class Node {
  value: i32;
  next: ?Node;
  constructor(value: i32, next: ?Node) {
    this.value = value;
    this.next = next;
  }
}

function mayThrow(i: i32, limit: i32): i32 {
  'noinline';
  gc();
  if (i >= limit) throw new Error('at ' + String(i));
  return i;
}

// The last values before the throw count.
function changed(limit: i32): void {
  'noinline';
  let i: i32 = -1;
  let u: u32 = 4294967295;
  let n: ?u32 = null;
  let s: i32 | string = 'none';
  let list: ?Node = null;
  try {
    for (;;) {
      i++;
      u -= 2;
      list = new Node(-i, list);
      n = i === 1 ? undefined : u;
      s = -i - 1;
      mayThrow(i, limit);
      s = 'done ' + String(i);
    }
  } catch (e) {
    print(e.message, i, u, n, s, list?.value, list?.next?.value);
  }
}
changed(0);
changed(1);
changed(3);

// A value that is computed in the try, but not stored before the throw.
function notStored(limit: i32): void {
  'noinline';
  let i: i32 = 7;
  let u: u32 = 2147483648;
  try {
    i = mayThrow(3, limit) - 5;
    u = u + (mayThrow(4, limit): u32);
    i = i * 2;
  } catch (e) {
    print(e.message, i, u);
    return;
  }
  print('no throw', i, u);
}
notStored(3);
notStored(4);
notStored(5);

// A cast that fails leaves the variable as it was, for the next iteration too.
function casts(x: any): void {
  'noinline';
  let i: i32 = -3;
  let sum: i32 = 0;
  for (let k: i32 = 0; k < 3; ++k) {
    try {
      sum += i;
      i = x[k];
      sum += i;
    } catch (e) {
      sum -= 100;
      continue;
    } finally {
      sum -= 1;
    }
  }
  print('casts', i, sum);
}
casts({'0': 5, '1': 1.5, '2': -5});

// Nested, with a value that the inner catch changes and the outer one reads.
function nested(a: i32, b: i32): void {
  'noinline';
  let u: u32 = 1;
  let o: {x: i32} = {x: a};
  try {
    try {
      u = u << 31 >>> 0;
      mayThrow(a, 0);
      u = 5;
    } catch (e) {
      u++;
      o = {x: o.x - 1};
      mayThrow(b, 0);
      u++;
    }
    u += 10;
  } catch (e) {
    print(e.message, u, o.x);
    return;
  }
  print('nested', u, o.x);
}
nested(-1, -1);
nested(1, -1);
nested(1, 2);

})();

// CHECK-LABEL: at 0 0 4294967293 4294967293 -1 0 undefined
// CHECK-NEXT: at 1 1 4294967291 undefined -2 -1 0
// CHECK-NEXT: at 3 3 4294967287 4294967287 -4 -3 -2
// CHECK-NEXT: at 3 7 2147483648
// CHECK-NEXT: at 4 -2 2147483648
// CHECK-NEXT: no throw -4 2147483652
// CHECK-NEXT: casts -5 -96
// CHECK-NEXT: nested 15 -1
// CHECK-NEXT: nested 2147483660 0
// CHECK-NEXT: at 2 2147483649 0

