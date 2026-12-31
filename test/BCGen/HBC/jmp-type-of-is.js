/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -fno-inline -target=HBC -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -O -fno-inline %s | %FileCheck --match-full-lines %s

// JmpTypeOfIs has a form with an 8-bit offset and one with a 32-bit offset.
// Check which one is used, and that both jump to the right place, forward and
// backward. Direct/jmp-type-of-is.js and test/jit/*jmp-type-of-is.js use this
// file too.

// The index of the first element that is not a number.
function nearBackward(a) {
  var i = -1;
  do {
    ++i;
  } while (typeof a[i] === "number");
  return i;
}
// CHKBC-LABEL: Function<nearBackward>(
// CHKBC: JmpTypeOfIs {{.*}}L1,

// The same, with more than 128 bytes in the loop.
function farBackward(a) {
  var i = -1;
  do {
    ++i;
    a.length; a.length; a.length; a.length; a.length; a.length; a.length;
    a.length; a.length; a.length; a.length; a.length; a.length; a.length;
    a.length; a.length; a.length; a.length; a.length; a.length; a.length;
    a.length; a.length; a.length; a.length; a.length; a.length; a.length;
  } while (typeof a[i] === "number");
  return i;
}
// CHKBC-LABEL: Function<farBackward>(
// CHKBC: JmpTypeOfIsLong {{.*}}L1,

function nearForward(x) {
  if (typeof x === "string")
    return "string";
  return "other";
}
// CHKBC-LABEL: Function<nearForward>(
// CHKBC: JmpTypeOfIs {{.*}}L1,

// Each path has more than 127 bytes, because either can come first.
function farForward(x) {
  if (typeof x === "string") {
    x.length; x.length; x.length; x.length; x.length; x.length; x.length;
    x.length; x.length; x.length; x.length; x.length; x.length; x.length;
    x.length; x.length; x.length; x.length; x.length; x.length; x.length;
    x.length; x.length; x.length; x.length; x.length; x.length; x.length;
    return "string";
  }
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  x.length; x.length; x.length; x.length; x.length; x.length; x.length;
  return "other";
}
// CHKBC-LABEL: Function<farForward>(
// CHKBC: JmpTypeOfIsLong {{.*}}L1,

print(nearBackward([1, 2, 3, "a"]), nearBackward(["a"]));
// CHECK: 3 0
print(farBackward([1, 2, 3, "a"]), farBackward(["a"]));
// CHECK-NEXT: 3 0
print(nearForward("a"), nearForward(1));
// CHECK-NEXT: string other
print(farForward("a"), farForward(1));
// CHECK-NEXT: string other
