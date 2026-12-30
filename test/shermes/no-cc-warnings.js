/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O -c -o %t.o %s 2>&1 | %FileCheck --allow-empty %s

// The generated C code compares a register with itself, and has comments with
// parts of strings. The C compiler must not warn about that.
// CHECK-NOT: warning

function id(x: any): any {
  return x;
}

function f(): any {
  let x: i32 = 0;
  try {
    x ||= id(0.5);
  } catch (e) {
  }
  return x;
}

print(f());
print("src/**/*.js", "a/*", "*/*", "/*/", "/", "12345678901234567890/*");
