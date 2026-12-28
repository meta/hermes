/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %python -c "import subprocess, sys; subprocess.run(sys.argv[1:], check=True, timeout=60)" \
// RUN:   %hermes -O -target=HBC %s | %FileCheck --match-full-lines %s

var re = /(?<a>x)/;
print("x".replace(re, "$<"));
// CHECK: $<
print("x".replace(re, "$<a"));
// CHECK-NEXT: $<a
print("x".replace(re, "$<a>$<a:$&"));
// CHECK-NEXT: x$<a:x

// The first opener consumes everything through the closing '>'.
print("x".replace(re, "[$<a$<a>]"));
// CHECK-NEXT: []

// Repeated unterminated references share one scan for a closing '>'.
var replacement = "$<".repeat(1000000);
print("x".replace(re, replacement) === replacement);
// CHECK-NEXT: true
