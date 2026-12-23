/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -dump-sema %s > /dev/null

// A fixup rewrite that collapses a union. When U is completed, [A] reaches
// the unexpanded G<U>, so U is [number] sorted and [A] looping. The fixup
// sorts [A], which is now [number], and dedupes it, so U collapses to
// [number] and its Type gets that tuple's info; the old union, and the keys
// that hold it, do not change. That makes the keys [U] and [[number]] of
// Box equal, though no key holds U's union directly, and the lookups find
// the earlier one by comparing keys. This failed at 48e89935307e ("cannot
// assign class K to class K2"): the parent kept U's arms and never
// collapsed it. No mutation of the table fails it.

type R = [A] | boolean; type A = G<U>; type G<T> = number;
type U = [A] | [number];
class Box<T> { v: T; constructor(v: T) { this.v = v; } }
type K = Box<[U]>; type K2 = Box<[[number]]>;
function f(k: K): void { const c: K2 = k; }
