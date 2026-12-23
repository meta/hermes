/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -fno-std-globals -typed -dump-sema %s 2>&1 >/dev/null | %FileCheck %s --match-full-lines

// A generic type alias keyed by a union whose hash the fixup changes. X
// expands GA<U> while U holds [A] looping (one sorted arm), so GA's table
// files the expansion under that hash. The fixup sorts U's [A], and the
// lookup of GA<U2> in f's signature, after the fixup, must find that
// expansion. Each expansion binds GA's parameters again, which warns about
// the variance of +T, so a second expansion shows as a second warning.
// Pins: leaving the union keys of GenericInfo<Type> out of FlowChecker's
// reverse index, or skipping the move of a record (two warnings).

type R = [A] | boolean; type A = G<U>; type U = [A] | string; type U2 = [A] | string; type G<T> = number;
type GA<+T> = [T] | {e: number};
type X = GA<U>;
function f(x: X): GA<U2> { return x; }

// CHECK: {{.*}}warning: type parameter variance not yet supported
// CHECK-NOT: warning:
