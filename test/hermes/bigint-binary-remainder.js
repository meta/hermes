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

print("BigInt Binary %");
// CHECK-LABEL: BigInt Binary %

print(exceptionName(numberPlusBigInt));
// CHECK-NEXT: TypeError

print(exceptionName(() => BigInt(-1) % BigInt(0)));
// CHECK-NEXT: RangeError

print(exceptionName(() => BigInt(0) % BigInt(0)));
// CHECK-NEXT: RangeError

print(typeAndValue(BigInt(0) % BigInt(1)));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt(1) % BigInt(2)));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt(1) % BigInt(-2)));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt(-1) % BigInt(-2)));
// CHECK-NEXT: bigint -1

print(typeAndValue(BigInt(-1) % BigInt(-2)));
// CHECK-NEXT: bigint -1

print(typeAndValue(BigInt("0xff") % BigInt("0x10")));
// CHECK-NEXT: bigint 15

print(typeAndValue(BigInt("0xfffe") % BigInt("0x10")));
// CHECK-NEXT: bigint 14

print(typeAndValue(BigInt("0xfffffffa") % BigInt("0x10")));
// CHECK-NEXT: bigint 10

print(typeAndValue(BigInt("0xfffffffffffffff3") % BigInt("0x10")));
// CHECK-NEXT: bigint 3

print(typeAndValue(BigInt("0xff") % BigInt("0x1000")));
// CHECK-NEXT: bigint 255

print(typeAndValue(BigInt("0xffdd") % BigInt("0x100000")));
// CHECK-NEXT: bigint 65501

print(typeAndValue(BigInt("0xffffffff") % BigInt("0x1000000000")));
// CHECK-NEXT: bigint 4294967295

print(typeAndValue(BigInt("0xffffffffffffffff") % BigInt("0x100000000000000000")));
// CHECK-NEXT: bigint 18446744073709551615

// Operands with several digits, exercising the multi-digit division paths.
print(typeAndValue(BigInt("1000000000000000000000000000000") % BigInt("7")));
// CHECK-NEXT: bigint 1

print(typeAndValue(-BigInt("1000000000000000000000000000000") % BigInt("7")));
// CHECK-NEXT: bigint -1

print(typeAndValue(BigInt("1000000000000000000000000000000") % (-BigInt("7"))));
// CHECK-NEXT: bigint 1

print(typeAndValue(BigInt("0x400000000000000000000000000003039") % BigInt("0x123456789")));
// CHECK-NEXT: bigint 3525594169

print(typeAndValue(-BigInt("0x400000000000000000000000000003039") % (-BigInt("0x123456789"))));
// CHECK-NEXT: bigint -3525594169

print(typeAndValue(BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") % BigInt("0x10000000000000000000000003")));
// CHECK-NEXT: bigint 8

print(typeAndValue(-BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") % BigInt("0x10000000000000000000000003")));
// CHECK-NEXT: bigint -8

print(typeAndValue(BigInt("0xffffffffffffffffffffffffffffffffffffffffffffffffff") % (-BigInt("0x10000000000000000000000003"))));
// CHECK-NEXT: bigint 8

print(typeAndValue(BigInt("0x800000000000000000000003") % BigInt("0x200000000000000000000001")));
// CHECK-NEXT: bigint 9903520314283042199192993792

print(typeAndValue(-BigInt("0x800000000000000000000003") % BigInt("0x200000000000000000000001")));
// CHECK-NEXT: bigint -9903520314283042199192993792

print(typeAndValue(BigInt("0x7fffffffffffffffdb4e667207d65c9d35e0d3973e628e26") % BigInt("0xffffffffffffffffffffffff00000000")));
// CHECK-NEXT: bigint 291508008111692015626493547220746538534

print(typeAndValue(BigInt("0x123456789abcdef0123456789abcdef") % BigInt("0x123456789abcdef0123456789abcdef0")));
// CHECK-NEXT: bigint 1512366075204170929049582354406559215

print(typeAndValue(-BigInt("0x123456789abcdef0123456789abcdef") % (-BigInt("0x123456789abcdef0123456789abcdef"))));
// CHECK-NEXT: bigint 0

print(typeAndValue(-BigInt("0x8000000000000000") % (-BigInt("1"))));
// CHECK-NEXT: bigint 0

print(typeAndValue(-BigInt("0x10000000000000000") % BigInt("0x8000000000000000")));
// CHECK-NEXT: bigint 0

print(typeAndValue(BigInt("123450000000000000000000000000000000000000000") % BigInt("1000")));
// CHECK-NEXT: bigint 0

function numberPlusBigInt() {
  return (1+(BigInt(2)%BigInt(1)));
}
