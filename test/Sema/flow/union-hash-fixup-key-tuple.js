/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// As union-hash-fixup-key-alias.js, with tuple keys: a tuple's hash reads
// only its kind and size, so the records of [U] and [U2] share a bucket
// before and after the fixup, and do not move; the fixup's rewrite of U
// makes the two keys equal, and the lookups find the earlier one by
// comparing keys. h() then specializes Box 50 more times, after the fixup:
// equal keys may coexist in the table, and its growth does not assert, as
// the growth of a DenseMap keyed by the type arguments did. No mutation of
// the table fails it.

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type U2 = [A] | string; type G<T> = number;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
type K = Box<[U]>; type K2 = Box<[U2]>;
function f(k: K): void { const c: K2 = k; }
function h(): void {
  type B1 = Box<{f1: number}>;
  type B2 = Box<{f2: number}>;
  type B3 = Box<{f3: number}>;
  type B4 = Box<{f4: number}>;
  type B5 = Box<{f5: number}>;
  type B6 = Box<{f6: number}>;
  type B7 = Box<{f7: number}>;
  type B8 = Box<{f8: number}>;
  type B9 = Box<{f9: number}>;
  type B10 = Box<{f10: number}>;
  type B11 = Box<{f11: number}>;
  type B12 = Box<{f12: number}>;
  type B13 = Box<{f13: number}>;
  type B14 = Box<{f14: number}>;
  type B15 = Box<{f15: number}>;
  type B16 = Box<{f16: number}>;
  type B17 = Box<{f17: number}>;
  type B18 = Box<{f18: number}>;
  type B19 = Box<{f19: number}>;
  type B20 = Box<{f20: number}>;
  type B21 = Box<{f21: number}>;
  type B22 = Box<{f22: number}>;
  type B23 = Box<{f23: number}>;
  type B24 = Box<{f24: number}>;
  type B25 = Box<{f25: number}>;
  type B26 = Box<{f26: number}>;
  type B27 = Box<{f27: number}>;
  type B28 = Box<{f28: number}>;
  type B29 = Box<{f29: number}>;
  type B30 = Box<{f30: number}>;
  type B31 = Box<{f31: number}>;
  type B32 = Box<{f32: number}>;
  type B33 = Box<{f33: number}>;
  type B34 = Box<{f34: number}>;
  type B35 = Box<{f35: number}>;
  type B36 = Box<{f36: number}>;
  type B37 = Box<{f37: number}>;
  type B38 = Box<{f38: number}>;
  type B39 = Box<{f39: number}>;
  type B40 = Box<{f40: number}>;
  type B41 = Box<{f41: number}>;
  type B42 = Box<{f42: number}>;
  type B43 = Box<{f43: number}>;
  type B44 = Box<{f44: number}>;
  type B45 = Box<{f45: number}>;
  type B46 = Box<{f46: number}>;
  type B47 = Box<{f47: number}>;
  type B48 = Box<{f48: number}>;
  type B49 = Box<{f49: number}>;
  type B50 = Box<{f50: number}>;
}
