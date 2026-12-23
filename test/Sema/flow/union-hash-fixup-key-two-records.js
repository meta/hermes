/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// Two records of one table hold the rewritten union directly and share a
// bucket before the rewrite: K and L specialize Box2<U, [number]> and
// Box2<U, [string]> while U holds [A] looping (one sorted arm), and a
// tuple's hash reads only its kind and size. The fixup sorts U's [A], which
// changes U's hash, so both records move: the first leaves the bucket by a
// swap-remove that puts the second in its place, and the second must then
// be found at its updated position. The lookups in f, after the fixup, must
// find both. Pins: SpecializationTable::refile not updating the position of
// the record swapped into the removed one's place (asserts in Debug builds:
// the stale position indexes past the end of the bucket).

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type U2 = [A] | string; type G<T> = number;
class Box2<T, S> { t: T; s: S; constructor(t: T, s: S) { this.t = t; this.s = s; } }
type K = Box2<U, [number]>; type L = Box2<U, [string]>;
function f(k: K, l: L): void {
  const c: Box2<U2, [number]> = k;
  const d: Box2<U2, [string]> = l;
}
