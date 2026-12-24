/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// Non-ASCII characters whose low byte is the last character of a list the
// parser matches ('9', '-', 'x', 'f') must not parse as that character.

function parse(s) {
  try {
    return String(BigInt(s));
  } catch (e) {
    return e.name;
  }
}

print(parse('\u0139'));
// CHECK: SyntaxError
print(parse('1\u0139'));
// CHECK-NEXT: SyntaxError
print(parse('\u012D5'));
// CHECK-NEXT: SyntaxError
print(parse('0\u01781'));
// CHECK-NEXT: SyntaxError
print(parse('0x\u0166'));
// CHECK-NEXT: SyntaxError
print(9n == '\u0139');
// CHECK-NEXT: false
print('\u0139' < 10n);
// CHECK-NEXT: false

// UTF-16 strings that do hold a valid literal still parse.
print(parse('\u00A012\u00A0'));
// CHECK-NEXT: 12
print(parse('-0x10\u2028'));
// CHECK-NEXT: SyntaxError
print(parse('0x10\u2028'));
// CHECK-NEXT: 16
