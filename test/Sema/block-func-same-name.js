/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -Xasync-generators -dump-sema %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Functions in a block can have the same name in loose mode, but only if none
// of them is a generator or async.

{
  function valid() {}
  function valid() {}
  function valid() {}
}

{
  function a() {}
  function* a() {}
}

{
  function* b() {}
  function b() {}
}

{
  async function c() {}
  async function c() {}
}

switch (1) {
  case 1:
    function d() {}
  case 2:
    async function* d() {}
}

{
  async function* f() {}
  function f() {}
}

// In different blocks, it's always valid.
{
  function* e() {}
  {
    function e() {}
  }
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}block-func-same-name.js:21:13: error: Identifier 'a' is already declared
// CHECK-NEXT:  function* a() {}
// CHECK-NEXT:            ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:20:12: note: previous declaration
// CHECK-NEXT:  function a() {}
// CHECK-NEXT:           ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:26:12: error: Identifier 'b' is already declared
// CHECK-NEXT:  function b() {}
// CHECK-NEXT:           ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:25:13: note: previous declaration
// CHECK-NEXT:  function* b() {}
// CHECK-NEXT:            ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:31:18: error: Identifier 'c' is already declared
// CHECK-NEXT:  async function c() {}
// CHECK-NEXT:                 ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:30:18: note: previous declaration
// CHECK-NEXT:  async function c() {}
// CHECK-NEXT:                 ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:38:21: error: Identifier 'd' is already declared
// CHECK-NEXT:    async function* d() {}
// CHECK-NEXT:                    ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:36:14: note: previous declaration
// CHECK-NEXT:    function d() {}
// CHECK-NEXT:             ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:43:12: error: Identifier 'f' is already declared
// CHECK-NEXT:  function f() {}
// CHECK-NEXT:           ^
// CHECK-NEXT:{{.*}}block-func-same-name.js:42:19: note: previous declaration
// CHECK-NEXT:  async function* f() {}
// CHECK-NEXT:                  ^
// CHECK-NEXT:Emitted 5 errors. exiting.
