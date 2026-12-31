/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -transform-ts %s | %FileCheck %s --match-full-lines

'use strict';

// Words that are only reserved in strict mode can be names after `declare`.
declare var static: number, let: package, yield: typeof let;
declare const enum E { let = 1, static = 2, a = let | static, b = (yield) }
declare enum interface { a }
declare function public(static: number, {let, private}, ...yield: T[]): void;
declare function f<package>(static: package): static is package;
declare class let extends static implements package, let<T> {
  constructor(private package: T, interface);
  [static]: T;
  [let: string]: T;
  m(static, cb: (package: T, let?) => interface): asserts static;
}
declare class implements {}
declare class implements<T> extends let.a {}
declare class Mixed extends mixin({static, package: let}) {}
declare class Inner extends mixin(class implements {}, class implements I {}) {
  @static x: number;
}
declare type static = interface;
declare type A = {[package in B]: new (private) => C extends infer static ? static : D};
declare interface I<out static> {}
declare namespace static {
  import private = let.a;
  class package {}
  namespace private { var protected: T; }
  export { static, package as b };
}
declare module "m" {
  import static, {let, a as package} from "a";
  import * as private from "a";
  export default let;
}
declare module "n" {
  // This class has no name.
  export default class implements I {}
}

class Member {
  declare [static]: number;
  declare x: (package: string) => void;
}

print('done');
// CHECK: done
