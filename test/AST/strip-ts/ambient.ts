/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes --transform-ts %s | %FileCheck --match-full-lines %s
// RUN: printf 'export declare let x: T; export default interface A {} import type y = require("m"); export as namespace N' | %hermesc -transform-ts -commonjs -dump-transformed-ast -pretty-json - | %FileCheck --check-prefix=EXPORT --match-full-lines %s

// Everything after `declare` is only a type.
declare const undefinedConstant: number;
declare class Missing { constructor(private x: number); }
@undefinedDecorator declare class Missing1 {}
declare namespace Missing2 { const x: number; }
declare enum Missing3 { a }
declare var undefinedVar: number;
declare global { interface Array<T> { last(): T; } }
print(typeof undefinedConstant, typeof Missing, typeof Missing2);
// CHECK: undefined undefined undefined

// Also without `declare`, if there are only types.
namespace Types {
  export interface A {}
  namespace B { export type C = A; }
  import D = B.C;
  type E = D;
  export declare interface F {}
  export type {A};
}
print(typeof Types);
// CHECK-NEXT: undefined

let definite!: number;
print(definite);
// CHECK-NEXT: undefined

// Nothing is left.
// EXPORT:   "body": []
