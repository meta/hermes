/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-ts -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Reserved words are not allowed as names in this module, and `type` is only
// allowed once.
import {type if} from 'm';
import {type as if} from 'm';
import {type as as if} from 'm';
export {type default};
export type {a, if as b};
import type {type d, e} from 'm';
export type {type d, e} from 'm';
export {type c as};

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}import-export-type-error.ts:12:14: error: Invalid local name for import
// CHECK-NEXT:import {type if} from 'm';
// CHECK-NEXT:             ^~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:13:17: error: Invalid local name for import
// CHECK-NEXT:import {type as if} from 'm';
// CHECK-NEXT:                ^~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:14:20: error: Invalid local name for import
// CHECK-NEXT:import {type as as if} from 'm';
// CHECK-NEXT:                   ^~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:15:14: error: Invalid exported name
// CHECK-NEXT:export {type default};
// CHECK-NEXT:             ^~~~~~~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:16:17: error: Invalid exported name
// CHECK-NEXT:export type {a, if as b};
// CHECK-NEXT:                ^~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:17:14: error: 'type' is not allowed for a name if the declaration has it
// CHECK-NEXT:import type {type d, e} from 'm';
// CHECK-NEXT:             ^~~~~~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:18:14: error: 'type' is not allowed for a name if the declaration has it
// CHECK-NEXT:export type {type d, e} from 'm';
// CHECK-NEXT:             ^~~~~~
// CHECK-NEXT:{{.*}}import-export-type-error.ts:19:18: error: 'identifier' expected in export clause
// CHECK-NEXT:export {type c as};
// CHECK-NEXT:       ~~~~~~~~~~^
// CHECK-NEXT:Emitted 8 errors. exiting.
