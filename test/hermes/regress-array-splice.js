/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// splice that deletes every element and inserts none must delete the
// trailing elements.

print('splice');
// CHECK: splice

var removed = [];
var arr = new Proxy([], {
  deleteProperty(target, p) {
    removed.push(p);
    return Reflect.deleteProperty(target, p);
  },
});
arr.push('a', 'b', 'c');
arr.splice(0);
print(removed);
// CHECK-NEXT: 2,1,0

var arrayLike = {0: 1, length: 1};
print(Array.prototype.splice.call(arrayLike, 0), JSON.stringify(arrayLike));
// CHECK-NEXT: 1 {"length":0}
