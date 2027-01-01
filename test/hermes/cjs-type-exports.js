/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -parse-flow -commonjs %s | %FileCheck --match-full-lines %s
// RUN: mkdir -p %t && echo 'export type * from "./missing.js"; import {type A, a} from "./b.js"; var c = a; export {type A, c}; print(Object.keys(exports), c);' > %t/a.ts
// RUN: echo 'export var a = 1;' > %t/b.js
// RUN: %hermes -parse-ts -commonjs %t/a.ts %t/b.js | %FileCheck --match-full-lines --check-prefix=TS %s
// RUN: (! echo 'export enum E {A}' | %hermesc -parse-flow -commonjs -dump-ir - 2>&1) | %FileCheck %s --check-prefix=ENUM

// Types don't exist when the program runs, and neither do these files.
import type {A} from './missing.js';
import typeof B from './missing.js';
import {type C, typeof G} from './missing.js';
export type {H} from './missing.js';

type D = number;
var E = 1;
export type F = D;
export type {D, E};

print(Object.keys(exports).length);
// CHECK: 0

// The name of a type isn't a variable.
print(typeof A, typeof B, typeof C);
// CHECK-NEXT: undefined undefined undefined

// TS: c 1
// ENUM: error: this declaration cannot be exported
