/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -typed -fno-std-globals -O0 -dump-ir %s | %FileCheck --match-full-lines %s

'use strict';

// A field of an integer type starts as 0, like one of type number, and a union
// with one has the same default value as with number.

class C {
  i: i32;
  u: u32;
  s: u32 | string;
  b: boolean | i32;
}
new C();

// CHECK: {{.*}} = AllocTypedObjectInst {{.*}}, "i": string, 0: {{[a-z0-9]+}}, "u": string, 0: {{[a-z0-9]+}}, "s": string, "": string, "b": string, false: boolean
