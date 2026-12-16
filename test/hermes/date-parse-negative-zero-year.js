/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: TZ="MST+7" %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: TZ="MST+7" %shermes -exec %s | %FileCheck --match-full-lines %s

// The expanded year -000000 is invalid, but +000000 is year 0.

print('negative zero year');
// CHECK-LABEL: negative zero year
print(Date.parse('-000000-01-01T00:00:00Z'));
// CHECK-NEXT: NaN
print(Date.parse('-000000-01-01T00:00:00'));
// CHECK-NEXT: NaN
print(Date.parse('-000000'));
// CHECK-NEXT: NaN
print(new Date('-000000-01-01T00:00:00Z').getTime());
// CHECK-NEXT: NaN
print(Date.parse('+000000-01-01T00:00:00Z'));
// CHECK-NEXT: -62167219200000
print(Date.parse('-000001-01-01T00:00:00Z'));
// CHECK-NEXT: -62198755200000
