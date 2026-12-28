/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %shermes -ferror-limit=0 -typed -dump-sema %s 2>&1 ) | %FileCheckOrRegen --match-full-lines %s

// The length of a tuple cannot be written or called.

(function (t: [number, number]) {
  t.length = 1;
  t.length += 1;
  t.length ||= 1;
  ++t.length;
  t.length--;
  [t.length] = [1];
  ({a: t.length} = {a: 1});
  for (t.length of [1]);
  delete t.length;
  t.length = 'a';
  t.length();
  t.length<number>();
  t.unknown<number>();
  t.call<number>();
});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}tuple-length-error.js:13:5: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  t.length = 1;
// CHECK-NEXT:    ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:14:5: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  t.length += 1;
// CHECK-NEXT:    ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:15:5: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  t.length ||= 1;
// CHECK-NEXT:    ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:16:7: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  ++t.length;
// CHECK-NEXT:      ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:17:5: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  t.length--;
// CHECK-NEXT:    ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:18:6: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  [t.length] = [1];
// CHECK-NEXT:     ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:19:10: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  ({a: t.length} = {a: 1});
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:20:10: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  for (t.length of [1]);
// CHECK-NEXT:         ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:21:3: error: ft: cannot delete property of typed object
// CHECK-NEXT:  delete t.length;
// CHECK-NEXT:  ^~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:22:3: error: ft: incompatible assignment type: cannot implicitly cast from "a" to number
// CHECK-NEXT:  t.length = 'a';
// CHECK-NEXT:  ^~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:22:5: error: ft: cannot assign to the length of a tuple
// CHECK-NEXT:  t.length = 'a';
// CHECK-NEXT:    ^~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:23:3: error: ft: callee is not a function
// CHECK-NEXT:  t.length();
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:24:3: error: ft: callee is not a function
// CHECK-NEXT:  t.length<number>();
// CHECK-NEXT:  ^~~~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:25:5: error: ft: unknown tuple property
// CHECK-NEXT:  t.unknown<number>();
// CHECK-NEXT:    ^~~~~~~
// CHECK-NEXT:{{.*}}tuple-length-error.js:26:5: error: ft: unknown tuple property
// CHECK-NEXT:  t.call<number>();
// CHECK-NEXT:    ^~~~
// CHECK-NEXT:Emitted 15 errors. exiting.
