/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s

function exceptionName(l) {
  try {
    l();
  } catch (e) {
    return e.name;
  }

  return undefined;
}

function typeAndValue(v) {
  return typeof(v) + " " + v;
}

print("BigInt Binary *");
// CHECK-LABEL: BigInt Binary *

print(exceptionName(numberPlusBigInt));
// CHECK-NEXT: TypeError

print(exceptionName(() => BigInt(-1) / BigInt(0)));
// CHECK-NEXT: RangeError

print(typeAndValue(BigInt(1) / BigInt(1)));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt(1) / BigInt(-1)));
// CHECK-NEXT: bigint -1

print(typeAndValue(BigInt(-1) / BigInt(-1)));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt(-1) / BigInt(-1)));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt("0xff") / BigInt("0x100")));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt("0xffff") / BigInt("0x10000")));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt("0xffffffff") / BigInt("0x100000000")));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt("0xffffffffffff") / BigInt("0x10000000000000000")));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt("0xff") / BigInt("0x10")));
// CHECK-NEXT: bigint 15

print(typeAndValue(BigInt("0xffff") / BigInt("0x10")));
// CHECK-NEXT: bigint 4095

print(typeAndValue(BigInt("0xffffffff") / BigInt("0x10")));
// CHECK-NEXT: bigint 268435455

print(typeAndValue(BigInt("0xffffffffffffffff") / BigInt("0x10")));
// CHECK-NEXT: bigint 1152921504606846975

// Operands with several digits, exercising the multi-digit division paths.
print(typeAndValue(BigInt("1000000000000000000000000000000") / BigInt("7")));
// CHECK-NEXT: bigint 142857142857142857142857142857

print(typeAndValue(-BigInt("1000000000000000000000000000000") / BigInt("7")));
// CHECK-NEXT: bigint -142857142857142857142857142857

print(typeAndValue(BigInt("1000000000000000000000000000000") / (-BigInt("7"))));
// CHECK-NEXT: bigint -142857142857142857142857142857

print(typeAndValue(BigInt("0x400000000000000000000000000003039") / BigInt("0x123456789")));
// CHECK-NEXT: bigint 278536508877463011192534451200

print(typeAndValue(-BigInt("0x400000000000000000000000000003039") / (-BigInt("0x123456789"))));
// CHECK-NEXT: bigint 278536508877463011192534451200

print(typeAndValue(BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") / BigInt("0x10000000000000000000000003")));
// CHECK-NEXT: bigint 1267650600228229401496703205373

print(typeAndValue(-BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") / BigInt("0x10000000000000000000000003")));
// CHECK-NEXT: bigint -1267650600228229401496703205373

print(typeAndValue(BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") / (-BigInt("0x10000000000000000000000003"))));
// CHECK-NEXT: bigint -1267650600228229401496703205373

print(typeAndValue(BigInt("0x800000000000000000000003") / BigInt("0x200000000000000000000001")));
// CHECK-NEXT: bigint 3

print(typeAndValue(-BigInt("0x800000000000000000000003") / BigInt("0x200000000000000000000001")));
// CHECK-NEXT: bigint -3

print(typeAndValue(BigInt("0x7fffffffffffffffdb4e667207d65c9d35e0d3973e628e26") / BigInt("0xffffffffffffffffffffffff00000000")));
// CHECK-NEXT: bigint 9223372036854775807

print(typeAndValue(BigInt("0x123456789abcdef0123456789abcdef") / BigInt("0x123456789abcdef0123456789abcdef0")));
// CHECK-NEXT: bigint 0

print(typeAndValue(-BigInt("0x123456789abcdef0123456789abcdef") / (-BigInt("0x123456789abcdef0123456789abcdef"))));
// CHECK-NEXT: bigint 1

print(typeAndValue(-BigInt("0x8000000000000000") / (-BigInt("1"))));
// CHECK-NEXT: bigint 9223372036854775808

print(typeAndValue(-BigInt("0x10000000000000000") / BigInt("0x8000000000000000")));
// CHECK-NEXT: bigint -2

print(typeAndValue(BigInt("123450000000000000000000000000000000000000000") / BigInt("1000")));
// CHECK-NEXT: bigint 123450000000000000000000000000000000000000

function numberPlusBigInt() {
  return (1+(BigInt(2)/BigInt(1)));
}
