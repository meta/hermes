/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -fno-inline -target=HBC -dump-bytecode -pretty-disassemble=false %s | %FileCheck --check-prefix=CHKBC %s

// The largest offset of a short jump is 127. A forward jump with an offset of
// 130 in the long form gets the short form, because that is 3 bytes smaller.

print('jump limit');
// CHECK-LABEL: jump limit

function fits(c, x, y) {
  if (c) {
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = -x; x = -x; x = -x;
  }
  return x;
}
// CHKBC-LABEL: Function<fits>(
// CHKBC: JmpFalse 127<Addr8>
print(fits(true, 3, 1), fits(false, 2, 1));
// CHECK-NEXT: -3 2

function tooFar(c, x, y) {
  if (c) {
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = -x; x = -x;
  }
  return x;
}
// CHKBC-LABEL: Function<tooFar>(
// CHKBC: JmpFalseLong 131<Addr32>
print(tooFar(true, 3, 1), tooFar(false, 2, 1));
// CHECK-NEXT: 3 2

// A jump that only fits after the jump inside it has been shortened. If it
// landed at a wrong offset, x would be negated or the function would not
// return.
function nested(c, d, x, y) {
  if (d) y = y * y;
  if (typeof c === 'string') {
    if (d) x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = x * y; x = x * y; x = x * y; x = x * y; x = x * y;
    x = x * y; x = -x; x = -x; x = -x; x = -x; x = -x;
  }
  return x;
}
// CHKBC-LABEL: Function<nested>(
// CHKBC: JmpTypeOfIs 127<Addr8>
// CHKBC: JmpFalse 7<Addr8>
print(nested('', true, 3, 1), nested('', false, 3, 1), nested(0, true, 2, 1));
// CHECK-NEXT: -3 -3 2
