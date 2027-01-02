/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s
"use strict";

// $SHBuiltin.createSuppressedError() creates the error for disposal. It
// doesn't depend on the global, and the error has no message.

var Original = SuppressedError;
globalThis.SuppressedError = function () { print("replaced"); };

function create(error, suppressed) {
  return $SHBuiltin.createSuppressedError(error, suppressed);
}
var e = create(1, "two");
print(Object.getPrototypeOf(e) === Original.prototype, Error.isError(e));
// CHECK: true true
print(Object.getOwnPropertyNames(e).filter((key) => key !== "stack").join());
// CHECK-NEXT: error,suppressed
for (var key of ["error", "suppressed"])
  print(key, JSON.stringify(Object.getOwnPropertyDescriptor(e, key)));
// CHECK-NEXT: error {"value":1,"writable":true,"enumerable":false,"configurable":true}
// CHECK-NEXT: suppressed {"value":"two","writable":true,"enumerable":false,"configurable":true}

// The builtin itself isn't in the stack trace.
print(e.stack.includes("createSuppressedError"));
// CHECK-NEXT: false
print(e.stack.split("\n")[0]);
// CHECK-NEXT: SuppressedError
