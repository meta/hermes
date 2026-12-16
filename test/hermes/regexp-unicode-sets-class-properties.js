/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s
// REQUIRES: regexp_unicode_properties

print('RegExp unicodeSets class property escapes');
// CHECK-LABEL: RegExp unicodeSets class property escapes
print(new RegExp('\\P{Any}--a', 'v').source);
// CHECK-NEXT: \P{Any}--a

print(/^[\p{Lu}--[A-Z]]$/v.test('A'), /^[\p{Lu}--[A-Z]]$/v.test('\u0100'), /^[\p{Lu}&&\p{ASCII}]$/v.test('\u0100'));
// CHECK-NEXT: false true false

// Case-insensitive semantics: leaves are case folded before set operations
// and complements, unlike the u flag.
print(/\P{ASCII}/iv.test('K'), /\P{ASCII}/iu.test('K'), /^\P{Lowercase}/iv.test('A'), /^\P{Lowercase}/iu.test('A'));
// CHECK-NEXT: false true false true
print('aAbBcC4#'.replaceAll(/\p{Lowercase_Letter}/giv, 'X'), 'aAbBcC4#'.replaceAll(/[^\P{Lowercase_Letter}]/giv, 'X'), 'aAbBcC4#'.replaceAll(/[^\P{Lowercase_Letter}]/giu, 'X'));
// CHECK-NEXT: XXXXXX4# XXXXXX4# aAbBcC4#
print(/[\p{Lu}--[A-Z]]/vi.test('a'), /[\p{Lu}--[A-Z]]/vi.test('\u0101'), /[\p{Lu}--[A-Z]]/v.test('\u0101'));
// CHECK-NEXT: false true false

// MaybeSimpleCaseFolding applies to every property, including the special
// ASCII property.
print(/\p{ASCII}/vi.test('K'), /[\p{ASCII}]/vi.test('K'), /\P{ASCII}/vi.test('K'), /\p{ASCII}/ui.test('K'), /[\p{Lu}&&\p{ASCII}]/vi.test('K'), /[\p{Any}--\p{ASCII}]/vi.test('K'));
// CHECK-NEXT: true true false true true false
