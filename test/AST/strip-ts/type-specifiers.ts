/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs -transform-ts %s %S/type-specifiers-dep.ts %S/type-specifiers-dep2.ts %S/type-specifiers-dep3.ts | %FileCheck --match-full-lines %s
// RUN: %hermes -commonjs -transform-ts -O0 %s %S/type-specifiers-dep.ts %S/type-specifiers-dep2.ts %S/type-specifiers-dep3.ts | %FileCheck --match-full-lines %s

// Specifiers with `type` are removed, but the module is still loaded if there
// are no others. Declarations with `type` don't load it: there is no module
// `none.ts`.

import {type T, value, type default as D} from './type-specifiers-dep.ts';
// CHECK: dep
import {type U} from './type-specifiers-dep2.ts';
// CHECK-NEXT: dep2
export {type W} from './type-specifiers-dep3.ts';
// CHECK-NEXT: dep3
export {type T as T1, value as value1} from './type-specifiers-dep.ts';
export {type T as T2};
export type {T as T3};
export type {T as T4} from './none.ts';
export type * from './none.ts';
export type * as ns from './none.ts';
import type {V} from './none.ts';

let x: T | U | V | D = value;
print(x, Object.keys(exports));
// CHECK-NEXT: 5 value1
