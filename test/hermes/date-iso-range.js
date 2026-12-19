/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: TZ=UTC %hermes -O %s | %FileCheck --match-full-lines %s

// Date Time String Format strings with out-of-range fields are invalid.

var invalid = [
  '1999-00-00',
  '1999-00-01',
  '1999-13-01',
  '1999-01-00',
  '1999-01-32',
  '1999-01-01T25:00Z',
  '1999-01-01T24:01Z',
  '1999-01-01T24:00:01Z',
  '1999-01-01T24:00:00.001Z',
  '1999-01-01T10:60Z',
  '1999-01-01T10:00:60Z',
  '1999-01-01T10:00+24:00',
  '1999-01-01T10:00+01:60',
  '1999-01-01T25:00',
  '1999-01-01T10:60',
  '1999-13',
];
// Any day up to 31 is accepted, as in V8, and 24:00 is the end of the day.
var valid = [
  '1999-02-31',
  '1999-01-31',
  '1999-12',
  '1999-01-01T24:00Z',
  '1999-01-01T23:59:59.999+23:59',
  '1999-01-01T00:00-23:59',
  '1999-01-01T24:00',
];
print(invalid.map(s => s + '=' + Date.parse(s)).join('\n'));
// CHECK: 1999-00-00=NaN
// CHECK-NEXT: 1999-00-01=NaN
// CHECK-NEXT: 1999-13-01=NaN
// CHECK-NEXT: 1999-01-00=NaN
// CHECK-NEXT: 1999-01-32=NaN
// CHECK-NEXT: 1999-01-01T25:00Z=NaN
// CHECK-NEXT: 1999-01-01T24:01Z=NaN
// CHECK-NEXT: 1999-01-01T24:00:01Z=NaN
// CHECK-NEXT: 1999-01-01T24:00:00.001Z=NaN
// CHECK-NEXT: 1999-01-01T10:60Z=NaN
// CHECK-NEXT: 1999-01-01T10:00:60Z=NaN
// CHECK-NEXT: 1999-01-01T10:00+24:00=NaN
// CHECK-NEXT: 1999-01-01T10:00+01:60=NaN
// CHECK-NEXT: 1999-01-01T25:00=NaN
// CHECK-NEXT: 1999-01-01T10:60=NaN
// CHECK-NEXT: 1999-13=NaN
print(valid.map(s => new Date(s).toISOString()).join('\n'));
// CHECK-NEXT: 1999-03-03T00:00:00.000Z
// CHECK-NEXT: 1999-01-31T00:00:00.000Z
// CHECK-NEXT: 1999-12-01T00:00:00.000Z
// CHECK-NEXT: 1999-01-02T00:00:00.000Z
// CHECK-NEXT: 1999-01-01T00:00:59.999Z
// CHECK-NEXT: 1999-01-01T23:59:00.000Z
// CHECK-NEXT: 1999-01-02T00:00:00.000Z
