/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// The anonymous union [U] | {e: number} of BE is completed before U, so it
// keeps [U] looping, and Box is keyed by it with one sorted arm. The
// fixup's union pass reaches it before U and leaves it as it is; the
// re-lookup loop, after U's [A] is sorted, rewrites it, sorting [U], and
// then looks it up. The equal argument of Box in f is built after the
// fixup, with two sorted arms, and must find that specialization. Pins:
// UnionType::setCanonicalTypes keeping the cached hash ("cannot assign
// class BE to class Box<...>"). Skipping the move of the record does not
// fail it: the re-lookup loop then misses and files the same
// specialization again under the new hash.

type R = [A] | {r: number};
type BE = Box<[U] | {e: number}>;
type U = [A] | {u: number}; type A = G<U>; type G<T> = number;
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
function f(b: BE): void {
  const c: Box<[[number] | {u: number}] | {e: number}> = b;
}
