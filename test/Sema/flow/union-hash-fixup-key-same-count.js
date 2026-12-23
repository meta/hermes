/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// A fixup rewrite that keeps a union's non-looping count but changes its
// arms. When U is completed, X and Y are two temporary classes and [A]
// reaches the unexpanded G<U>: three sorted arms (X, Y, string) and [A]
// looping. The fixup then dedupes X and Y, which became one specialization
// of C, and sorts [A]: three sorted arms again. U's hash does not change,
// so no record moves, but the keys [U] and [U2] of Box become equal, and
// the lookups find the earlier one by comparing keys. No mutation of the
// table fails it.

class C<T> {}
type R = [A] | boolean; type A = G<U>; type G<T> = number;
type U = [A] | X | Y | string; type X = C<U>; type Y = C<U>;
type U2 = [A] | X | string;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
type K = Box<[U]>; type K2 = Box<[U2]>;
function f(k: K): void { const c: K2 = k; }
