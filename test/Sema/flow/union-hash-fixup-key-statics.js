/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// As union-hash-fixup-key-alias.js: the fixup makes the keys of K and K2
// equal, and later lookups find K's record. K2's class is still checked,
// and Box.s in its body must still name that class, so the code that
// enumerates Box's specializations (GenericInfo::forEachSpecialization)
// must still list K2's. Pins: UnionType::setCanonicalTypes keeping U's
// cached hash ("cannot assign class K to class K2").

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type U2 = [A] | string; type G<T> = number;
class Box<T> {
  static s: number = 1;
  v: T;
  constructor(v: T) { this.v = v; }
  m(): number { return Box.s; }
}
type K = Box<U>; type K2 = Box<U2>;
function f(k: K): void { const c: K2 = k; }
