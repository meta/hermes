/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s
// REQUIRES: regexp_unicode_properties

print('RegExp unicodeSets property escapes');
// CHECK-LABEL: RegExp unicodeSets property escapes
print(/\p{Lu}/v.test('A'), /\P{Lu}/v.test('A'));
// CHECK-NEXT: true false
