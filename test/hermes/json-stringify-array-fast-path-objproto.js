/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// An element added to Object.prototype while JSON.stringify serializes an
// array must be seen at a later hole. This is a separate file from
// json-stringify-array-fast-path.js because an index added to Object.prototype
// disables the array fast path for the rest of the process, even after it is
// deleted.

// `objproto-data`.
var arr = [{toJSON() { Object.prototype[1] = 42; return 0; }}, , 2];
print(JSON.stringify(arr));
// CHECK: [0,42,2]
delete Object.prototype[1];
