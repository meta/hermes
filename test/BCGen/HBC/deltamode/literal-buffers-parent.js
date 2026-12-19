/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -O -emit-binary -out=%t.base.hbc %s && %hermesc -O -emit-binary -out=%t.update.hbc -base-bytecode %t.base.hbc %s && %hermes -b %t.update.hbc | %FileCheck --match-full-lines %s

// An object literal with a custom parent gets its own shape table entry, even
// when a plain object literal has the same keys. Reseeding from base bytecode
// that contains both must not add their shared key buffer twice.

var withParent = {__proto__: null, x: 1, y: 2};
var plain = {x: 3, y: 4};

print(Object.getPrototypeOf(withParent), withParent.x + withParent.y);
// CHECK: null 3
print(Object.getPrototypeOf(plain) === Object.prototype, plain.x + plain.y);
// CHECK-NEXT: true 7
