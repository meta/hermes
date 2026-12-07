/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s

print('RegExp unicodeSets (v flag)');
// CHECK-LABEL: RegExp unicodeSets (v flag)

function tryRegExp(pattern, flags) {
  try {
    new RegExp(pattern, flags);
    print('ok', pattern, flags);
  } catch (e) {
    print(e.constructor.name, e.message);
  }
}

// Flags and accessors.
print(/a/v.unicodeSets, /a/v.unicode, /a/u.unicodeSets, /a/.unicodeSets);
// CHECK-NEXT: true false false false
print(/a/dgimsvy.flags, /a/v.flags, /a/vi.flags);
// CHECK-NEXT: dgimsvy v iv
print(RegExp.prototype.unicodeSets);
// CHECK-NEXT: undefined
print(Object.getOwnPropertyDescriptor(RegExp.prototype, 'unicodeSets').get.name);
// CHECK-NEXT: get unicodeSets
print(new RegExp(/a/v).flags, new RegExp(/a/v, 'gv').flags, RegExp(/a/v) === RegExp(/a/v));
// CHECK-NEXT: v gv false
print(/a/v.toString(), String(new RegExp('a', 'vy')));
// CHECK-NEXT: /a/v /a/vy
tryRegExp('a', 'uv');
// CHECK-NEXT: SyntaxError Invalid RegExp: Invalid flags
tryRegExp('a', 'vu');
// CHECK-NEXT: SyntaxError Invalid RegExp: Invalid flags
tryRegExp('a', 'vv');
// CHECK-NEXT: SyntaxError Invalid RegExp: Invalid flags
tryRegExp('a', 'v');
// CHECK-NEXT: ok a v

// The v flag implies the u flag everywhere outside of character classes.
print('a\u{1F600}b'.replace(/./gv, 'x'), 'a\u{1F600}b'.replace(/./g, 'x'));
// CHECK-NEXT: xxx xxxx
print(/^.$/v.test('\u{1F600}'), /^\u{1F600}$/v.test('\u{1F600}'));
// CHECK-NEXT: true true
print('\u{1F600}\u{1F600}'.split(/(?:)/v).length, '\u{1F600}\u{1F600}'.split(/(?:)/).length);
// CHECK-NEXT: 2 4
print([...'\u{1F600}x'.matchAll(/./gv)].map(m => m[0].length).join());
// CHECK-NEXT: 2,1
print('\u{1F600}'.match(/(?:)/gv).length, '\u{1F600}'.match(/(?:)/g).length);
// CHECK-NEXT: 2 3
print('\u{1F600}'.replace(/(?:)/gv, '-'), '\u{1F600}'.replace(/(?:)/g, '-') === '-\uD83D-\uDE00-');
// CHECK-NEXT: -😀- true
print(/\u212A/vi.test('k'), /\u212A/i.test('k'));
// CHECK-NEXT: true false
tryRegExp('\\a', 'v');
// CHECK-NEXT: SyntaxError Invalid RegExp: Invalid escape
tryRegExp('(?=a){1}', 'v');
// CHECK-NEXT: SyntaxError Invalid RegExp: Quantifier has nothing to repeat
tryRegExp('\\k<a>', 'v');
// CHECK-NEXT: SyntaxError Invalid RegExp: Nonexistent named capture reference

