/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// REQUIRES: shermes
// RUN: %shermes -typed -parse-ts -dump-transpiled-ast -pretty -script %s | %FileCheck %s --check-prefix=AST --implicit-check-not=TSAsExpression
// RUN: %shermes -O -typed -parse-ts -exec %s | %FileCheck %s --match-full-lines

// AST-COUNT-5: "type": "AsExpression"

type Value = number;
let calls = 0;

function read(xs: any, i: number): any {
  calls++;
  return xs[i];
}

function increment(xs: any, i: number): number {
  return ((read(xs, i) as any) as Value) + 1;
}

function array(x: any): number[] {
  return [x as number, 2];
}

function sum(a: number, b: number): number {
  return a + b;
}

print(sum(increment([3], 0) as number, array(7)[0] as number), calls);
// CHECK: 11 1
