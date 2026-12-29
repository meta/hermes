/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// A function that uses a variable before its declaration does not know the type
// that is inferred for it. What it stores there is checked, whatever that is.

'use strict';

(function () {

function str(x: any): any {
  return typeof x === 'string' ? `'${x}'` : String(x);
}

// The columns are the value of y after each of the stores, which start with the
// same value every time.
function late<T>(name: string, init: T): void {
  const after = (store: () => void): any => {
    y = init;
    try {
      store();
    } catch (e) {
      return e instanceof TypeError && y === init ? 'throws' : 'WRONG';
    }
    return str(y);
  };
  const test = (n: number): void => {
    print(name, str(init), n,
        after(() => { y = n | 0; }),
        after(() => { y = n >>> 0; }),
        after(() => { y = n; }),
        after(() => { y = -n; }),
        after(() => { y |= 1; }),
        after(() => { y ??= n; }),
        after(() => { y ||= n; }),
        after(() => { y &&= n; }));
  };
  let y = init;
  test(7);
  test(1.5);
  test(-1);
  test(4294967295);
}
late<?i32>('?i32', 4);
late<?i32>('?i32', 0);
late<?i32>('?i32', null);
late<?u32>('?u32', 4);
late<?u32>('?u32', null);
late<u32 | string>('u32 | string', 4);
late<u32 | string>('u32 | string', '');
late<i32 | boolean>('i32 | boolean', 4);
late<i32 | boolean>('i32 | boolean', false);
late<i32>('i32', 4);
late<u32>('u32', 4);

// Values with a type of their own.
function typed(): void {
  const setInteger = (i: i32, u: u32, n: ?i32): void => {
    const attempt = (store: () => void): void => {
      try {
        store();
        print(x);
      } catch (e) {
        print(e.message, x);
      }
    };
    attempt(() => { x = i; });
    attempt(() => { x = u; });
    attempt(() => { x = n; });
  };
  const setNullable = (n: ?number, u: ?u32): any => {
    y = n;
    const first = y;
    y = u;
    return `${String(first)} ${String(y)}`;
  };
  const setNumber = (u: ?u32): number => {
    z = u;
    return z;
  };
  let x = (5: i32);
  let y = (5: ?i32);
  let z = (5: number);
  setInteger(-1, 2147483647, -2);
  setInteger(-3, 4294967295, null);
  print(setNullable(-1, null), setNullable(undefined, 7));
  try {
    setNullable(1, 4294967295);
  } catch (e) {
    print(e.message, y);
  }
  print(setNumber(4294967295));
  try {
    setNumber(null);
  } catch (e) {
    print(e.message, z);
  }
}
typed();

})();

// CHECK: ?i32 4 7 7 7 7 -7 5 4 4 7
// CHECK-NEXT: ?i32 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: ?i32 4 -1 -1 throws -1 1 5 4 4 -1
// CHECK-NEXT: ?i32 4 4294967295 -1 throws throws throws 5 4 4 throws
// CHECK-NEXT: ?i32 0 7 7 7 7 -7 1 0 7 0
// CHECK-NEXT: ?i32 0 1.5 1 1 throws throws 1 0 throws 0
// CHECK-NEXT: ?i32 0 -1 -1 throws -1 1 1 0 -1 0
// CHECK-NEXT: ?i32 0 4294967295 -1 throws throws throws 1 0 throws 0
// CHECK-NEXT: ?i32 null 7 7 7 7 -7 1 7 7 null
// CHECK-NEXT: ?i32 null 1.5 1 1 throws throws 1 throws throws null
// CHECK-NEXT: ?i32 null -1 -1 throws -1 1 1 -1 -1 null
// CHECK-NEXT: ?i32 null 4294967295 -1 throws throws throws 1 throws throws null
// CHECK-NEXT: ?u32 4 7 7 7 7 throws 5 4 4 7
// CHECK-NEXT: ?u32 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: ?u32 4 -1 throws 4294967295 throws 1 5 4 4 throws
// CHECK-NEXT: ?u32 4 4294967295 throws 4294967295 4294967295 throws 5 4 4 4294967295
// CHECK-NEXT: ?u32 null 7 7 7 7 throws 1 7 7 null
// CHECK-NEXT: ?u32 null 1.5 1 1 throws throws 1 throws throws null
// CHECK-NEXT: ?u32 null -1 throws 4294967295 throws 1 1 throws throws null
// CHECK-NEXT: ?u32 null 4294967295 throws 4294967295 4294967295 throws 1 4294967295 4294967295 null
// CHECK-NEXT: u32 | string 4 7 7 7 7 throws 5 4 4 7
// CHECK-NEXT: u32 | string 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: u32 | string 4 -1 throws 4294967295 throws 1 5 4 4 throws
// CHECK-NEXT: u32 | string 4 4294967295 throws 4294967295 4294967295 throws 5 4 4 4294967295
// CHECK-NEXT: u32 | string '' 7 7 7 7 throws 1 '' 7 ''
// CHECK-NEXT: u32 | string '' 1.5 1 1 throws throws 1 '' throws ''
// CHECK-NEXT: u32 | string '' -1 throws 4294967295 throws 1 1 '' throws ''
// CHECK-NEXT: u32 | string '' 4294967295 throws 4294967295 4294967295 throws 1 '' 4294967295 ''
// CHECK-NEXT: i32 | boolean 4 7 7 7 7 -7 5 4 4 7
// CHECK-NEXT: i32 | boolean 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: i32 | boolean 4 -1 -1 throws -1 1 5 4 4 -1
// CHECK-NEXT: i32 | boolean 4 4294967295 -1 throws throws throws 5 4 4 throws
// CHECK-NEXT: i32 | boolean false 7 7 7 7 -7 1 false 7 false
// CHECK-NEXT: i32 | boolean false 1.5 1 1 throws throws 1 false throws false
// CHECK-NEXT: i32 | boolean false -1 -1 throws -1 1 1 false -1 false
// CHECK-NEXT: i32 | boolean false 4294967295 -1 throws throws throws 1 false throws false
// CHECK-NEXT: i32 4 7 7 7 7 -7 5 4 4 7
// CHECK-NEXT: i32 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: i32 4 -1 -1 throws -1 1 5 4 4 -1
// CHECK-NEXT: i32 4 4294967295 -1 throws throws throws 5 4 4 throws
// CHECK-NEXT: u32 4 7 7 7 7 throws 5 4 4 7
// CHECK-NEXT: u32 4 1.5 1 1 throws throws 5 4 4 throws
// CHECK-NEXT: u32 4 -1 throws 4294967295 throws 1 5 4 4 throws
// CHECK-NEXT: u32 4 4294967295 throws 4294967295 4294967295 throws 5 4 4 4294967295
// CHECK-NEXT: -1
// CHECK-NEXT: 2147483647
// CHECK-NEXT: -2
// CHECK-NEXT: -3
// CHECK-NEXT: Checked cast failed -3
// CHECK-NEXT: Checked cast failed -3
// CHECK-NEXT: -1 null undefined 7
// CHECK-NEXT: Checked cast failed 1
// CHECK-NEXT: 4294967295
// CHECK-NEXT: Checked cast failed 4294967295

