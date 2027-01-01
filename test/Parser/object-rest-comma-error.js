/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines

// A comma can follow the last spread in an object literal, but not the rest
// element of a pattern.
({...a,});
f({...a,});

({b, ...a,} = {});
// CHECK: {{.*}}:[[@LINE-1]]:6: error: rest property must be last
// CHECK-NEXT: ({b, ...a,} = {});
// CHECK-NEXT:      ^~~~

({...a,}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:3: error: rest property must be last
// CHECK-NEXT: ({...a,}) => 1;
// CHECK-NEXT:   ^~~~

[{x: {...a,}}] = [];
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:7: error: rest property must be last
// CHECK-NEXT: [{x: {...a,}}] = [];
// CHECK-NEXT:       ^~~~

async ({...a,}) => 1;
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:9: error: rest property must be last
// CHECK-NEXT: async ({...a,}) => 1;
// CHECK-NEXT:         ^~~~
// CHECK-NEXT: Emitted 4 errors. exiting.
