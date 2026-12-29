/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -typed -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// Converting a symbol to a number or a string throws. The optimizer must not
// remove the operation, even if its result is not used.

function neg(s: symbol): string {
  try { -(s: any); } catch (e) { return 'caught'; }
  return 'not caught';
}
function not(s: symbol): string {
  try { ~(s: any); } catch (e) { return 'caught'; }
  return 'not caught';
}
function inc(s: symbol): string {
  let x: any = s;
  try { x++; } catch (e) { return 'caught'; }
  return 'not caught';
}
// The operand may be a symbol, but doesn't have to.
function union(s: symbol | number): string {
  try { -(s: any); } catch (e) { return 'caught'; }
  return 'not caught';
}
function add(s: symbol): string {
  try { 'a' + (s: any); } catch (e) { return 'caught'; }
  return 'not caught';
}
function mul(s: symbol, x: number): string {
  try { (s: any) * x; } catch (e) { return 'caught'; }
  return 'not caught';
}
function shift(s: symbol, x: number): string {
  try { x >>> (s: any); } catch (e) { return 'caught'; }
  return 'not caught';
}
function less(s: symbol, x: number): string {
  try { (s: any) < x; } catch (e) { return 'caught'; }
  return 'not caught';
}
function lessBranch(s: symbol, x: number): string {
  try { if ((s: any) < x) return 'less'; } catch (e) { return 'caught'; }
  return 'not caught';
}
function lessSame(s: symbol): string {
  try { return String((s: any) <= (s: any)); } catch (e) { return 'caught'; }
}
// These don't convert the symbol.
function noThrow(s: symbol, x: number): string {
  try {
    return String(!(s: any)) + String((s: any) == x) + String(void (s: any));
  } catch (e) { return 'caught'; }
}

const s: symbol = Symbol('a');
print(neg(s), not(s), add(s), mul(s, 1), shift(s, 1), less(s, 1));
// CHECK: caught caught caught caught caught caught
print(lessBranch(s, 1), lessSame(s));
// CHECK-NEXT: caught caught
print(inc(s), union(s), union(1));
// CHECK-NEXT: caught caught not caught
print(noThrow(s, 1));
// CHECK-NEXT: falsefalseundefined
