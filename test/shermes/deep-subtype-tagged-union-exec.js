/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O0 -dump-ir -Xdump-functions=depth %s | %FileCheck --match-full-lines --check-prefix=HEADER %s
// RUN: %shermes -typed -O -dump-ir -Xdump-functions=depth %s | %FileCheck --match-full-lines --check-prefix=OPT %s
// RUN: %shermes -typed -verify-ir -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -verify-ir -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O -verify-ir %s | %FileCheck --match-full-lines %s

// A recursive tagged union whose variants differ only in a literal tag (DS9).
// The literals lower to string, so Neg and Not lower to the same structure
// under two reserved ids, which are equivalent. The union of depth's
// parameter keeps one of them: null and one exact-object arm. The unions in
// the arg fields were built while the variants were unfilled and keep both;
// their spellings inside the header are not arms of the parameter's union.

(function main() {

type Neg = {op: "neg", arg: Expr | null, val: number};
type Not = {op: "not", arg: Expr | null, val: number};
type Expr = Neg | Not;

function depth(e: Expr | null): number {
  if (e === null) return 0;
  // Flow does not narrow the union for the property read.
  const node: Expr = (e: any);
  return 1 + depth(node.arg);
}

// A literal under the union constraint is rejected, so each node has the
// type of its variant.
const n3: Neg = {op: "neg", arg: null, val: 3};
const n2: Not = {op: "not", arg: n3, val: 2};
const n1: Neg = {op: "neg", arg: n2, val: 1};
print(depth(n1));
// CHECK: 3

})();

// HEADER: function depth(e: null|exactObject(op: string, arg: null|^1|exactObject(op: string, arg: null|^2|^1, val: number), val: number)): number [typed]

// At -O the parameter keeps its one exact-object arm, and the read of arg
// takes the narrowed parameter, typed with that arm.
// OPT: function depth(e: null|exactObject(op: string, arg: null|^1|exactObject(op: string, arg: null|^2|^1, val: number), val: number)): number [{{.*}}]
// OPT: %{{[0-9]+}} = PrLoadInst (:null|exactObject(op: string, arg: null|^1|exactObject(op: string, arg: null|^2|^1, val: number), val: number)) %{{[0-9]+}}: exactObject(op: string, arg: null|^1|exactObject(op: string, arg: null|^2|^1, val: number), val: number), 1: number, "arg": string
