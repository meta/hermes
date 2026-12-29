/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -O0 -dump-ir %s 2>&1) | %FileCheckOrRegen --match-full-lines %s

// These builtins need the types that only the typed mode has.
$SHBuiltin.fastArrayLength([]);
$SHBuiltin.fastArrayPop([], 1);
$SHBuiltin.objectKeys({});
$SHBuiltin.objectValues({});
$SHBuiltin.objectEntries({});

// Auto-generated content below. Please do not modify manually.

// CHECK:{{.*}}shbuiltin-untyped-error.js:11:1: error: fastArrayLength cannot be used in untyped mode
// CHECK-NEXT:$SHBuiltin.fastArrayLength([]);
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}shbuiltin-untyped-error.js:12:1: error: fastArrayPop cannot be used in untyped mode
// CHECK-NEXT:$SHBuiltin.fastArrayPop([], 1);
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}shbuiltin-untyped-error.js:13:1: error: objectKeys cannot be used in untyped mode
// CHECK-NEXT:$SHBuiltin.objectKeys({});
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}shbuiltin-untyped-error.js:14:1: error: objectValues cannot be used in untyped mode
// CHECK-NEXT:$SHBuiltin.objectValues({});
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:{{.*}}shbuiltin-untyped-error.js:15:1: error: objectEntries cannot be used in untyped mode
// CHECK-NEXT:$SHBuiltin.objectEntries({});
// CHECK-NEXT:^~~~~~~~~~~~~~~~~~~~~~~~~~~~
// CHECK-NEXT:Emitted 5 errors. exiting.
