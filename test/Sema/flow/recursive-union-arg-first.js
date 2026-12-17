/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck %s

// A recursive union of 16 variants that list the recursive field first, the
// generator of dz 01a2817a-841a. Type checking and the dumper compare every
// pair of arms of each `E | null`; with `arg` first, equals walked the arms
// of the two unions before `val` told two arms apart, and nothing it found
// equal was kept. This took 8 s in an ASan Debug build.

// CHECK: %union.[[U:[0-9]+]] = union(null{{( \| %object\.[0-9]+){16}\)}}
// CHECK: %function.{{[0-9]+}} = function(e: %union.[[U]]): %union.[[U]]

(function main() {
class C0 { x: number; constructor() { this.x = 0; } }
class C1 { x: number; constructor() { this.x = 1; } }
class C2 { x: number; constructor() { this.x = 2; } }
class C3 { x: number; constructor() { this.x = 3; } }
class C4 { x: number; constructor() { this.x = 4; } }
class C5 { x: number; constructor() { this.x = 5; } }
class C6 { x: number; constructor() { this.x = 6; } }
class C7 { x: number; constructor() { this.x = 7; } }
class C8 { x: number; constructor() { this.x = 8; } }
class C9 { x: number; constructor() { this.x = 9; } }
class C10 { x: number; constructor() { this.x = 10; } }
class C11 { x: number; constructor() { this.x = 11; } }
class C12 { x: number; constructor() { this.x = 12; } }
class C13 { x: number; constructor() { this.x = 13; } }
class C14 { x: number; constructor() { this.x = 14; } }
class C15 { x: number; constructor() { this.x = 15; } }
type E =
  | {arg: E | null, op: string, val: C0}
  | {arg: E | null, op: string, val: C1}
  | {arg: E | null, op: string, val: C2}
  | {arg: E | null, op: string, val: C3}
  | {arg: E | null, op: string, val: C4}
  | {arg: E | null, op: string, val: C5}
  | {arg: E | null, op: string, val: C6}
  | {arg: E | null, op: string, val: C7}
  | {arg: E | null, op: string, val: C8}
  | {arg: E | null, op: string, val: C9}
  | {arg: E | null, op: string, val: C10}
  | {arg: E | null, op: string, val: C11}
  | {arg: E | null, op: string, val: C12}
  | {arg: E | null, op: string, val: C13}
  | {arg: E | null, op: string, val: C14}
  | {arg: E | null, op: string, val: C15};
function g(e: E | null): E | null { return e; }
print(g(null));
})();
