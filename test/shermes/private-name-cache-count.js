/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -emit-c %s -o - | %FileCheck %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines --check-prefix=EXEC %s

// The GC finds the entries of the private name cache through this count.

class A {
  #x = 1;
  get() { return this.#x; }
  has(o) { return #x in o; }
}
// The cache of has() is never used.
print(new A().get());
gc();
print(new A().get());
// EXEC: 1
// EXEC-NEXT: 1

// The private name and the hidden class die in every round, and the same cache
// entry sees new ones that may reuse their id and address.
function make(Base) {
  return class extends Base {
    #x = 'private';
    get() { return this.#x; }
  };
}
class Base {
  constructor(n) {
    for (let i = 0; i < n; ++i) this['p' + i] = 'public';
  }
}
let good = 0;
for (let i = 0; i < 50; ++i) {
  const C = make(Base);
  if (new C(i % 7).get() === 'private') ++good;
  if (i % 3 === 0) gc();
}
print(good);
// EXEC-NEXT: 50

// CHECK: SHPrivateNameCacheEntry private_name_cache_data{{\[}}[[NUM:[1-9][0-9]*]]{{\]}};
// CHECK: .num_private_name_cache_entries = [[NUM]],
