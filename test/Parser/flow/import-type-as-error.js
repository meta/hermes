/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-flow -dump-ast -ferror-limit=0 %s 2>&1) | %FileCheckOrRegen %s --match-full-lines

// Reserved words are not allowed as local names.
import {type as if} from 'm';
import {type as as if} from 'm';

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}import-type-as-error.js:11:17: error: Invalid local name for import
// CHECK-NEXT:import {type as if} from 'm';
// CHECK-NEXT:                ^~
// CHECK-NEXT:{{.*}}import-type-as-error.js:12:20: error: Invalid local name for import
// CHECK-NEXT:import {type as as if} from 'm';
// CHECK-NEXT:                   ^~
// CHECK-NEXT:Emitted 2 errors. exiting.
