/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -emit-binary -out %t-base.hbc %S/Inputs/shared-key-buffer-base.js.in
// RUN: %hermes -O -emit-binary -base-bytecode %t-base.hbc -out %t-self.hbc %S/Inputs/shared-key-buffer-base.js.in && %hermes %t-self.hbc | %FileCheck --match-full-lines --check-prefix=BASE %s
// RUN: %hermes -O -emit-binary -base-bytecode %t-base.hbc -out %t-update.hbc %s && %hermes %t-update.hbc | %FileCheck --match-full-lines %s

// Compile against a base bytecode whose shape table has two entries sharing
// one key buffer: first the base source itself, which adds no key lists, then
// this file, which adds one. Run both results.

// BASE: null 2

var a = {__proto__: null, a: 1};
var b = {a: 2};
var c = {x: 3, y: 4};
print(Object.getPrototypeOf(a), b.a, c.x, c.y);
// CHECK: null 2 3 4
