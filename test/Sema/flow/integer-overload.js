/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Werror -typed -dump-sema %s | %FileCheck --match-full-lines %s

'use strict';

// The arguments of an overloaded method have no expected type. The inference
// for a generic overload does not change the types of its integer arguments, so
// it has no effect on the other overloads. The result type tells the overload.

let i: i32 = 5;
let n: number = 5;
let cond: boolean = true;

class GenericFirst {
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: u32): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32, y: i32): boolean { return true; }
}
let a1 = new GenericFirst().m(1, i & 7);
// CHECK: Decl %d.{{[0-9]+}} 'a1' Let : boolean
let a2 = new GenericFirst().m(1, n >>> 0 & ((i: any): u32));
// CHECK: Decl %d.{{[0-9]+}} 'a2' Let : boolean
// Here the inference would make the type of the argument a number.
let a3 = new GenericFirst().m(1, cond ? i & 7 : i);
// CHECK: Decl %d.{{[0-9]+}} 'a3' Let : boolean
let a4 = new GenericFirst().m('a', ((i: any): u32) & 7);
// CHECK: Decl %d.{{[0-9]+}} 'a4' Let : string

class GenericLast {
  @Hermes.final @Hermes.overload
  m(x: i32, y: i32): boolean { return true; }
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: u32): string { return 'generic'; }
}
let b1 = new GenericLast().m(1, i & 7);
// CHECK: Decl %d.{{[0-9]+}} 'b1' Let : boolean

// The inference for m<T> fails, because there is no argument for y.
class NotInferredFirst {
  @Hermes.final @Hermes.overload
  m<T>(x: u32, y: T[]): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32): boolean { return true; }
}
let c1 = new NotInferredFirst().m(i >>> 1);
// CHECK: Decl %d.{{[0-9]+}} 'c1' Let : boolean

class NotInferredLast {
  @Hermes.final @Hermes.overload
  m(x: i32): boolean { return true; }
  @Hermes.final @Hermes.overload
  m<T>(x: u32, y: T[]): string { return 'generic'; }
}
let d1 = new NotInferredLast().m(i >>> 1);
// CHECK: Decl %d.{{[0-9]+}} 'd1' Let : boolean

// The same for an integer in a union, and for a number.
class Nullable {
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: ?u32): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32, y: ?i32): boolean { return true; }
}
let e1 = new Nullable().m(1, cond ? i & 7 : null);
// CHECK: Decl %d.{{[0-9]+}} 'e1' Let : boolean
class ForNumber {
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: u32): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32, y: number): boolean { return true; }
}
let e2 = new ForNumber().m(1, n & 7);
// CHECK: Decl %d.{{[0-9]+}} 'e2' Let : boolean

// The type parameter is inferred from the type that the argument has.
class NextToTypeParameter {
  @Hermes.final @Hermes.overload
  m<T>(x: T | u32): T { throw null; }
  @Hermes.final @Hermes.overload
  m(x: string): boolean { return true; }
}
let g1 = new NextToTypeParameter().m(i & 7);
// CHECK: Decl %d.{{[0-9]+}} 'g1' Let : i32
let g2 = new NextToTypeParameter().m(n & 7);
// CHECK: Decl %d.{{[0-9]+}} 'g2' Let : number

class NextToTypeParameterAndNull {
  @Hermes.final @Hermes.overload
  m<T>(x: ?T | u32): T { throw null; }
  @Hermes.final @Hermes.overload
  m(x: string): boolean { return true; }
}
let g3 = new NextToTypeParameterAndNull().m(i & 7);
// CHECK: Decl %d.{{[0-9]+}} 'g3' Let : i32

// The type parameter becomes an i32 before n | 0 is visited, but that still is
// a number.
class ForNumberOrString {
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: string): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32, y: number): boolean { return true; }
  @Hermes.final @Hermes.overload
  m(x: number, y: number): bigint { return 1n; }
}
let h1 = new ForNumberOrString().m(cond ? i : n | 0, 5);
// CHECK: Decl %d.{{[0-9]+}} 'h1' Let : bigint

// An argument is not visited again without need. For the cast of 2, that would
// report a warning.
let indexer: {[i32]: number} = {};
let j1 = new ForNumber().m(1, indexer[i = 2] & 7);
// CHECK: Decl %d.{{[0-9]+}} 'j1' Let : boolean

// The literal of an array still gets its type from the generic overload.
class Literals {
  @Hermes.final @Hermes.overload
  m<T>(x: T, y: ('a' | 'b')[]): string { return 'generic'; }
  @Hermes.final @Hermes.overload
  m(x: i32, y: i32): boolean { return true; }
}
let f1 = new Literals().m(1, ['a']);
// CHECK: Decl %d.{{[0-9]+}} 'f1' Let : string
