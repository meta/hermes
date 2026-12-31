/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Xasync-generators -dump-sema %s 2>&1) | %FileCheck %s --match-full-lines

async function* static() { 'use strict'; }
// CHECK: {{.*}}:[[@LINE-1]]:17: error: 'static' is a reserved word in strict mode
// CHECK-NEXT: async function* static() { 'use strict'; }
// CHECK-NEXT:                 ^~~~~~

(async function* eval() { 'use strict'; });
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:18: error: cannot declare 'eval' in strict mode
// CHECK-NEXT: (async function* eval() { 'use strict'; });
// CHECK-NEXT:                  ^~~~

async function* params(x = {await}) {}
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:29: error: await is not a valid identifier name in an async function
// CHECK-NEXT: async function* params(x = {await}) {}
// CHECK-NEXT:                             ^~~~~

({
  async *body() { return {await}; },
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:27: error: await is not a valid identifier name in an async function
// CHECK-NEXT:   async *body() { return {await}; },
// CHECK-NEXT:                           ^~~~~

  async *equal(x, x) {},
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:19: error: cannot declare two parameters with the same name 'x'
// CHECK-NEXT:   async *equal(x, x) {},
// CHECK-NEXT:                   ^

  // These are valid.
  async *static() { 'use strict'; },
  async *inner() { return function() { return {await}; }; },
});

async function* equal(x, x) {}
// CHECK-NEXT: Emitted 5 errors. exiting.
