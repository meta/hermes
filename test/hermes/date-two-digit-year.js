/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: TZ=UTC %hermes -O %s | %FileCheck --match-full-lines %s

// A two-digit year is in the range 1950-2049, in both orders of day and month.

print('two digits');
// CHECK-LABEL: two digits
print(new Date('Sunday, 06-Nov-94 08:49:37 GMT').toISOString());
// CHECK-NEXT: 1994-11-06T08:49:37.000Z
print(new Date('Mon, 15 Jul 19 14:33:22 +0300').toISOString());
// CHECK-NEXT: 2019-07-15T11:33:22.000Z
print(new Date('Sat Jan 01 00').toISOString());
// CHECK-NEXT: 2000-01-01T00:00:00.000Z
print(new Date('Fri Jan 01 49 00:00:00 GMT').toISOString());
// CHECK-NEXT: 2049-01-01T00:00:00.000Z
print(new Date('Sun Jan 01 50 00:00:00 GMT').toISOString());
// CHECK-NEXT: 1950-01-01T00:00:00.000Z
print(new Date('Fri Jan 01 99 00:00:00 GMT').toISOString());
// CHECK-NEXT: 1999-01-01T00:00:00.000Z

// Strings printed by toString() and toUTCString() for the first century are
// still read back as the same date.
print('four digits');
// CHECK-LABEL: four digits
var d = new Date('0019-07-15T00:00:00Z');
print(d.toUTCString());
// CHECK-NEXT: Mon, 15 Jul 0019 00:00:00 GMT
print(Date.parse(d.toUTCString()) === d.getTime());
// CHECK-NEXT: true
print(Date.parse(d.toString()) === d.getTime());
// CHECK-NEXT: true
