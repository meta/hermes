/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -w -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// An object literal with a method, an accessor or a key like __proto__ has type
// 'any', but all of its properties are checked.

const method: any = {
  m(): string {
    return 1;
  },
  after: (function (): string {
    return 2;
  }),
};
const accessors: any = {
  get x(): string {
    return 3;
  },
  set x(v: number) {
    const s: string = v;
  },
};
const proto: any = {
  __proto__: {
    m(): string {
      return 4;
    },
  },
  after: (function (): string {
    return 5;
  }),
};
const constrained: {a: string} = {
  m(): void {},
  a: 6,
};
const generic: any = {
  m<T>(x: T): T {
    return x;
  },
};
const computed: any = {
  [(1: string)](): void {},
};

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}object-method-error.js:15:5: error: ft: return value incompatible with return type: cannot return 1 as string
// CHECK-NEXT:    return 1;
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:18:5: error: ft: return value incompatible with return type: cannot return 2 as string
// CHECK-NEXT:    return 2;
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:23:5: error: ft: return value incompatible with return type: cannot return 3 as string
// CHECK-NEXT:    return 3;
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:26:11: error: ft: incompatible initialization type: cannot assign number to string
// CHECK-NEXT:    const s: string = v;
// CHECK-NEXT:          ^~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:32:7: error: ft: return value incompatible with return type: cannot return 4 as string
// CHECK-NEXT:      return 4;
// CHECK-NEXT:      ^~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:36:5: error: ft: return value incompatible with return type: cannot return 5 as string
// CHECK-NEXT:    return 5;
// CHECK-NEXT:    ^~~~~~~~~
// CHECK-NEXT:{{.*}}object-method-error.js:41:6: error: ft: incompatible property type for 'a'
// CHECK-NEXT:  a: 6,
// CHECK-NEXT:     ^
// CHECK-NEXT:{{.*}}object-method-error.js:44:4: error: ft: type parameters not supported on function expressions
// CHECK-NEXT:  m<T>(x: T): T {
// CHECK-NEXT:   ^
// CHECK-NEXT:{{.*}}object-method-error.js:49:4: error: ft: cast from incompatible type
// CHECK-NEXT:  [(1: string)](): void {},
// CHECK-NEXT:   ^~~~~~~~~~~
// CHECK-NEXT:Emitted 9 errors. exiting.
