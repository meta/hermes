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

print('RegExp unicodeSets properties of strings');
// CHECK-LABEL: RegExp unicodeSets properties of strings

function err(p, f) {
  try { new RegExp(p, f || 'v'); return 'ok'; }
  catch (e) { return e.message.replace('Invalid RegExp: ', ''); }
}
var props = [
  'Basic_Emoji', 'Emoji_Keycap_Sequence', 'RGI_Emoji_Modifier_Sequence',
  'RGI_Emoji_Flag_Sequence', 'RGI_Emoji_Tag_Sequence', 'RGI_Emoji_ZWJ_Sequence',
  'RGI_Emoji'
];
// Properties of strings can be used with v, at the top level and in classes.
print(props.map(p => err('\\p{' + p + '}') + '/' + err('[\\p{' + p + '}]')).join(';'));
// CHECK-NEXT: ok/ok;ok/ok;ok/ok;ok/ok;ok/ok;ok/ok;ok/ok
// They cannot be negated.
print(props.map(p => err('\\P{' + p + '}')).join(';'));
// CHECK-NEXT: Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings
print(err('[^\\p{Basic_Emoji}]'), err('[^[\\p{Basic_Emoji}]]'), err('[^\\p{RGI_Emoji}&&\\q{abc}]'), err('[^\\p{RGI_Emoji}&&\\p{ASCII}]'), err('[^a--\\p{RGI_Emoji}]'));
// CHECK-NEXT: Negated character class may contain strings Negated character class may contain strings Negated character class may contain strings ok ok
// They are only valid with the v flag, exactly by name, without a value.
print(props.map(p => err('\\p{' + p + '}', 'u')).join(';'));
// CHECK-NEXT: Invalid property name;Invalid property name;Invalid property name;Invalid property name;Invalid property name;Invalid property name;Invalid property name
print(err('\\p{RGI_Emoji=Yes}'), err('\\p{rgi_emoji}'), err('\\p{Basic_Emoji}', 'i'), err('\\p{Emoji}', 'u'));
// CHECK-NEXT: Invalid property name Invalid property name ok ok

var scotland = '\u{1F3F4}\u{E0067}\u{E0062}\u{E0073}\u{E0063}\u{E0074}\u{E007F}';
var england = '\u{1F3F4}\u{E0067}\u{E0062}\u{E0065}\u{E006E}\u{E0067}\u{E007F}';
var healthWorker = '\u{1F468}\u{1F3FE}‍⚕️';
var belgium = '\u{1F1E7}\u{1F1EA}';
print(/^\p{RGI_Emoji}$/v.test('⚽'), /^\p{RGI_Emoji}$/v.test(healthWorker), /^\p{RGI_Emoji}$/v.test('\u{1F468}\u{1F3FE}'), /^\p{RGI_Emoji}$/v.test('a'), /^\p{RGI_Emoji}$/v.test(belgium));
// CHECK-NEXT: true true true false true
print(/^\p{RGI_Emoji_Tag_Sequence}$/v.test(scotland), new RegExp('^[\\p{RGI_Emoji_Tag_Sequence}--\\q{' + scotland + '}]$', 'v').test(scotland), new RegExp('^[\\p{RGI_Emoji_Tag_Sequence}--\\q{' + scotland + '}]$', 'v').test(england));
// CHECK-NEXT: true false true
var kc = /^[\p{Emoji_Keycap_Sequence}\p{ASCII}\q{\u{1F1E7}\u{1F1EA}|abc}xyz0-9]$/v;
print(kc.test('4️⃣'), kc.test('_'), kc.test(belgium), kc.test('abc'), kc.test('x'), kc.test('4'), kc.test('ab'), kc.test('\u{1F1E7}'));
// CHECK-NEXT: true true true true true true false false
print(/[\p{RGI_Emoji_Flag_Sequence}\p{RGI_Emoji_Tag_Sequence}]/v.test(belgium), /[\p{RGI_Emoji_Flag_Sequence}\p{RGI_Emoji_Tag_Sequence}]/v.test(england), /[\p{RGI_Emoji_Flag_Sequence}]/v.test('\u{1F1E7}'), /\p{RGI_Emoji_Flag_Sequence}/v.test('\u{1F1E7}' + belgium));
// CHECK-NEXT: true true false true
// Longest match first: the ZWJ sequence wins over its modifier sequence prefix.
print(('x' + healthWorker + 'y').match(/\p{RGI_Emoji}/v)[0] === healthWorker, healthWorker.match(/\p{RGI_Emoji_Modifier_Sequence}/v)[0] === '\u{1F468}\u{1F3FE}', healthWorker.match(/\p{RGI_Emoji}+/gv).length);
// CHECK-NEXT: true true 1
// Basic_Emoji has both single code points and sequences with U+FE0F.
print(/^\p{Basic_Emoji}$/v.test('©️'), /^\p{Basic_Emoji}$/v.test('©'), /^\p{Basic_Emoji}$/v.test('⌚'), /^[\p{Basic_Emoji}--\q{©️}]$/v.test('©️'), /^[\p{Basic_Emoji}&&\p{ASCII}]$/v.test('#'), /^[\p{Basic_Emoji}&&\q{©️|x}]$/v.test('©️'));
// CHECK-NEXT: true false true false false true
print(/^\p{RGI_Emoji}$/vi.test(belgium), /^\p{Emoji_Keycap_Sequence}$/vi.test('#️⃣'), '\u{1F600}\u{1F600}'.match(/\p{RGI_Emoji}/gv).length, /(?<=\p{RGI_Emoji})x/v.test(belgium + 'x'), /(?<=\p{RGI_Emoji})x/v.test('\u{1F1E7}x'));
// CHECK-NEXT: true true 2 true false
// In a lookbehind, the longest string ending at the position wins: the whole
// ZWJ sequence rather than its suffix.
var family = '\u{1F469}‍\u{1F469}‍\u{1F467}';
print(/(?<=(\p{RGI_Emoji}))$/v.exec(family)[1] === family, /(?<=(\p{RGI_Emoji}))$/v.exec('x' + healthWorker)[1] === healthWorker);
// CHECK-NEXT: true true
print('abc'.replace(/[\p{RGI_Emoji}--\p{ASCII}]/gv, '-'), '\u{1F600}a' + belgium + '!'.replace(/\p{RGI_Emoji}/gv, '-'), ('\u{1F600}a' + belgium).replace(/\p{RGI_Emoji}/gv, '-'));
// CHECK-NEXT: abc 😀a🇧🇪! -a-
