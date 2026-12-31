/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

type A = {
  get a(x): T;
  get b<T>(): T;
  set c();
  set d(x): (T);
  set e(x?: T);
  set f(...x: T);
  set g(this: T);
  readonly hh(): T;
  readonly get i(): T;
  [x?: string]: T;
  [1e]: T;
  jj
  077: T;
  j: T k: T;
};

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}object-type-members-error.ts:11:3: error: a getter can't have parameters
// CHECK-NEXT:  get a(x): T;
// CHECK-NEXT:  ^~~~~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:12:8: error: an accessor can't have type parameters
// CHECK-NEXT:  get b<T>(): T;
// CHECK-NEXT:       ^~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:13:3: error: a setter must have one required parameter
// CHECK-NEXT:  set c();
// CHECK-NEXT:  ^~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:14:11: error: a setter can't have a return type
// CHECK-NEXT:  set d(x): (T);
// CHECK-NEXT:          ^~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:15:3: error: a setter must have one required parameter
// CHECK-NEXT:  set e(x?: T);
// CHECK-NEXT:  ^~~~~~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:16:3: error: a setter must have one required parameter
// CHECK-NEXT:  set f(...x: T);
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:17:3: error: a setter must have one required parameter
// CHECK-NEXT:  set g(this: T);
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:18:3: error: 'readonly' is only allowed for properties and index signatures
// CHECK-NEXT:  readonly hh(): T;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:19:3: error: 'readonly' is only allowed for properties and index signatures
// CHECK-NEXT:  readonly get i(): T;
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:20:4: error: invalid property name
// CHECK-NEXT:  [x?: string]: T;
// CHECK-NEXT:   ^~~~~~~~~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:21:4: error: invalid numeric literal
// CHECK-NEXT:  [1e]: T;
// CHECK-NEXT:   ^~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:23:3: error: Octal literals must use '0o' in strict mode
// CHECK-NEXT:  077: T;
// CHECK-NEXT:  ^~~
// CHECK-NEXT:{{.*}}object-type-members-error.ts:24:8: error: '}' expected at end of object type
// CHECK-NEXT:  j: T k: T;
// CHECK-NEXT:       ^
// CHECK-NEXT:{{.*}}object-type-members-error.ts:10:10: note: start of object type
// CHECK-NEXT:type A = {
// CHECK-NEXT:         ^
// CHECK-NEXT:Emitted 13 errors. exiting.
