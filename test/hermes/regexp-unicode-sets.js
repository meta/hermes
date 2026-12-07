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

// Character class syntax errors in v mode.
function err(p) {
  try { new RegExp(p, 'v'); return 'ok'; }
  catch (e) { return e.message.replace('Invalid RegExp: ', ''); }
}
print(['[(]', '[)]', '[{]', '[}]', '[/]', '[-]', '[|]', '[a-]', '[a&&&]'].map(err).join(';'));
// CHECK-NEXT: Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class
print(['[[]', '[]]', '[\\]', '[a', '[[a]'].map(err).join(';'));
// CHECK-NEXT: Character class not closed;Character class not closed;Character class not closed;Character class not closed;Character class not closed
print(['[&&]', '[!!]', '[##]', '[$$]', '[%%]', '[**]', '[++]', '[,,]', '[..]', '[::]', '[;;]', '[<<]', '[==]', '[>>]', '[??]', '[@@]', '[^^^]', '[``]', '[~~]', '[_^^]'].map(err).join(';'));
// CHECK-NEXT: Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class
print(['[&&&a]', '[a&&b--c]', '[a--b&&c]', '[ab&&c]', '[a&&b-c]', '[a-c&&b]'].map(err).join(';'));
// CHECK-NEXT: Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class;Invalid set operation in character class
print(['[\\d-a]', '[a-\\d]', '[[a]-b]', '[a-b-c]'].map(err).join(';'));
// CHECK-NEXT: Invalid character class;Invalid character class;Invalid character class;Invalid character class
print(['[b-a]', '[\\B]', '[\\c]', '[\\01]', '[\\a]', '\\q{a}'].map(err).join(';'));
// CHECK-NEXT: Character class range out of order;Invalid escape;Invalid escape;Invalid escape;Invalid escape;Invalid escape
print(['[a&b]', '[a\\-b]', '[\\&]', '[]', '[^]', '[\\d&&[0-9]]', '[\\w--[a-z]]', '[[a-c]--b]', '[\\0]', '[\\cA]', '[\\x41]', '[\\u{1F600}]', '[a&&b&&c]', '[a--b--c]', '[[[[a]]]]', '[\\b]', '[\\!\\#\\%\\,\\:\;\\<\\=\\>\\@\\`\\~]'].map(err).join(';'));
// CHECK-NEXT: ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok;ok
print(err('[' + '['.repeat(200) + 'a' + ']'.repeat(200) + ']'), err('[' + '['.repeat(201) + 'a' + ']'.repeat(201) + ']'));
// CHECK-NEXT: ok Pattern exceeds parse limits

// Union, intersection and subtraction semantics.
print(/[\da-f[xy][^[^z]]]/v.test('z'), /[\da-f[xy][^[^z]]]/v.test('g'), /^[\da-f[xy][^[^z]]]+$/v.test('0123456789abcdefxyz'));
// CHECK-NEXT: true false true
print(/[\d&&[02468]]/v.test('4'), /[\d&&[02468]]/v.test('3'), /^[\w&&[^a-zA-Z_]]+$/v.test('0123456789'), /[\w&&[^a-zA-Z_]]/v.test('a'));
// CHECK-NEXT: true false true false
print(/^[^\w&&[a-zA-Z_]]+$/v.test('0123456789!?'), /[^\w&&[a-zA-Z_]]/v.test('x'));
// CHECK-NEXT: true false
print(/^[[2-8]--[0-3]--5--[7-9]]+$/v.test('46'), /[[2-8]--[0-3]--5--[7-9]]/v.test('5'), /^[[0-57-8]--[1-34]--[5-7]]+$/v.test('08'), /[\d--[^02468]]/v.test('3'), /[\d--[^02468]]/v.test('2'));
// CHECK-NEXT: true false true false true
print(/[\d--[0-9]]/v.test('5'), /[\d--\w]/v.test('5'), /^[[\d[a-c]]--9]+$/v.test('012345678abc'), /[[3-7]--[0-7]]/v.test('5'), /^[[3-7]--[0-3]]+$/v.test('4567'));
// CHECK-NEXT: false false true false true
print(/[]/v.test('a'), /[^]/v.test('a'), /[^]/v.test('\n'), /[[a-c]--[]]/v.test('b'), /[[]&&[a-c]]/v.test('b'), /[[]--[a-c]]/v.test('b'));
// CHECK-NEXT: false true true true false false
print(/[\s]/v.test('\u2028'), /[\S]/v.test('\u2028'), /[\S]/v.test('a'), /^[\s\S]+$/v.test('a\n\u{1F600}'), /\D/v.test('\u{1F600}'), /^\D$/v.test('\u{1F600}'));
// CHECK-NEXT: true false true true true true
print(/^[\u{1F600}-\u{1F64F}]$/v.test('\u{1F600}'), /^[^a]$/v.test('\u{1F600}'));
// CHECK-NEXT: true true
print(/(?<=[\d--5])x/v.test('4x'), /(?<=[\d--5])x/v.test('5x'), /^[[a-c]&&[b-d]]{2}$/v.test('bc'), /^[[a-c]&&[b-d]]*$/v.test('bcbc'), /^[[a-c]&&[b-d]]+$/v.test('bca'));
// CHECK-NEXT: true false true true false

// Case-insensitive semantics: leaves are case folded before set operations
// and complements, unlike the u flag.
print(/^[\u0100-\u010D]+$/v.test('\u0100\u0101\u0102\u0103\u0104\u0105\u0106\u0107'), /[\u0100-\u010D]/v.test('a'), /^[\u0100\u0102\u0104\u0106]+$/vi.test('\u0100\u0101\u0102\u0103\u0104\u0105\u0106\u0107'), /^[\u0101\u0103\u0105\u0107]+$/vi.test('\u0100\u0101\u0102\u0103\u0104\u0105\u0106\u0107'), /[\u0100\u0102\u0104\u0106]/vi.test('a'));
// CHECK-NEXT: true false true true false
print(/^[\w&&[^a-z_]]+$/vi.test('0123456789'), /[\w&&[^a-z_]]/vi.test('A'), /[\w&&[^a-z_]]/vi.test('_'), /^[^\w&&[a-z_]]+$/vi.test('0123456789!?'), /[^\w&&[a-z_]]/vi.test('X'));
// CHECK-NEXT: true false false true false
print(/^[K&&\u212A]+$/vi.test('Kk\u212A'), /^[\u212A&&K]+$/vi.test('Kk\u212A'), /[K--k]/vi.test('K'), /[K--\u212A]/vi.test('k'), /[\u212A--k]/vi.test('\u212A'));
// CHECK-NEXT: true true false false false
print(/^[\d--[A-Z]]+$/vi.test('0123456789'), /[\d--[A-Z]]/vi.test('e'), /^[[\d[a-c]]--9]+$/vi.test('012345678abcABC'), /[[\d[a-c]]--9]/vi.test('9'), /[[\d[a-c]]--9]/vi.test('X'));
// CHECK-NEXT: true false true false false
print(/[^a]/vi.test('A'), /[^a]/ui.test('A'), /\W/vi.test('\u017F'), /\W/ui.test('\u017F'), /[\W]/vi.test('\u017F'), /\w/vi.test('\u212A'), /[\w]/vi.test('\u212A'));
// CHECK-NEXT: false false false false false true true

// Class string disjunctions: \q{...}
print(['[\\q{foo]', '[\\q{foo|]', '[\\q{a-b}]', '[\\q{(}]'].map(err).join(';'));
// CHECK-NEXT: Invalid character in character class;Invalid character in character class;Invalid character in character class;Invalid character in character class
print(['[^\\q{foo}]', '[^\\q{}]', '[^[\\q{foo}]]', '[^\\q{foo}&&\\q{bar}]', '[^\\q{foo}--\\q{bar}]'].map(err).join(';'));
// CHECK-NEXT: Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings;Negated character class may contain strings
print(['[\\q{\\w}]', '[\\q]', '\\q{a}', '[\\q{\\q{a}}]', '[\\q{a&&b}]'].map(err).join(';'));
// CHECK-NEXT: Invalid escape;Invalid escape;Invalid escape;Invalid escape;Invalid set operation in character class
print(['[^\\q{a|b|c}]', '[^\\q{foo}&&\\q{bar}&&a]', '[^a--\\q{foo}--\\q{bar}]', '[^\\q{foo|bar|0|5}&&\\d]', '[\\q{}]', '[\\q{|}]', '[\\q{a\\-b|a}]', '[\\q{\\b\\&}]', '[\\q{\\u{1F600}x}]'].map(err).join(';'));
// CHECK-NEXT: ok;ok;ok;ok;ok;ok;ok;ok;ok
function all(re, yes, no) {
  return yes.every(s => re.test(s)) && no.every(s => !re.test(s));
}
print(all(/^[\q{foo|bar|0|5}]$/v, ['foo', 'bar', '0', '5'], ['fo', 'baz', 'f']), all(/^[\q{foo|bar}[05]]$/v, ['foo', 'bar', '0', '5'], ['fo', 'baz']));
// CHECK-NEXT: true true
print(all(/^[\q{foo|bar|0|5}&&\q{bar}]$/v, ['bar'], ['foo', '0', '5', 'fo', 'baz']), all(/^[\q{foo|bar|0|5}&&\d]$/v, ['0', '5'], ['foo', 'bar', 'fo']));
// CHECK-NEXT: true true
print(all(/^[\q{foo|bar|0|5}--\q{foo}]$/v, ['bar', '0', '5'], ['foo', 'fo']), all(/^[\q{foo|bar|0|5}--\d]$/v, ['foo', 'bar'], ['0', '5', 'fo']), all(/^[\q{foo|bar|3|2|0}--\d]$/v, ['foo', 'bar'], ['0', '1', '2', '3']));
// CHECK-NEXT: true true true
print(all(/^[\q{foo|bar|0|5}&&\q{bAr}]$/vi, ['bar', 'bAr', 'BAR'], ['foo', '0', '5']), all(/^[\q{foo|bar|0|5}--\q{FoO}]$/vi, ['bar', 'bAr', 'BAR', '0', '5'], ['foo', 'FOO', 'fo']));
// CHECK-NEXT: true true
print(all(/^[\q{\u0100\u0102\u0104\u0106|AaAc}&&\q{\u0101\u0103\u0105\u0107}]$/vi, ['\u0100\u0102\u0104\u0106', '\u0101\u0103\u0105\u0107'], ['AaAc']), all(/^[\q{\u0100\u0102\u0104\u0106|AaAc}--\q{\u0101\u0103\u0105\u0107}]$/vi, ['AaAc', 'aAaC'], ['\u0100\u0102\u0104\u0106', '\u0101\u0103\u0105\u0107']));
// CHECK-NEXT: true true
print(all(/^[a-c\q{foo|bar}[]]$/v, ['a', 'b', 'c', 'foo', 'bar'], ['d']), all(/^[[a-c\q{foo|bar}]&&[]]$/v, [], ['a', 'b', 'c', 'foo', 'bar']), all(/^[[a-c\q{foo|bar}]--[]]$/v, ['a', 'b', 'c', 'foo', 'bar'], []), all(/^[[]--[a-c\q{foo|bar}]]$/v, [], ['a', 'foo']));
// CHECK-NEXT: true true true true
var res = /[\q{}]/v.exec('foo');
print(res !== null, res.length, JSON.stringify(res[0]), res.index);
// CHECK-NEXT: true 1 "" 0
// Longest strings match first, then single characters, then the empty string.
print(JSON.stringify(/[a-c\q{W|xy|xyz}]/v.exec('xyzabc')), JSON.stringify(/[a-c\q{W|xyz|xy}]/v.exec('xyzabc')), JSON.stringify(/[\q{W|xyz|xy}a-c]/v.exec('xyzabc')), JSON.stringify(/[\q{W|}a-c]/v.exec('abc')), JSON.stringify(/[\q{ab|abc}]/v.exec('abc')), JSON.stringify(/[\q{abc|ab}]c/v.exec('abc')));
// CHECK-NEXT: ["xyz"] ["xyz"] ["xyz"] ["a"] ["abc"] ["abc"]
print(JSON.stringify(/^[\q{ab|a}b]$/v.exec('ab')), JSON.stringify(/^[\q{ab|a}b]$/v.exec('a')), JSON.stringify('AbAB'.replace(/[\q{ab}]/gvi, 'x')), JSON.stringify('ab-AB-aB'.match(/[\q{ab|AB}]/gv)));
// CHECK-NEXT: ["ab"] ["a"] "xx" ["ab","AB"]
// Lookbehind, quantifiers, captures and backreferences.
print(JSON.stringify(/(?<=[\q{ab|b}])c/v.exec('abc')), JSON.stringify(/(?<=[\q{ab|b}])c/v.exec('xbc')), JSON.stringify(/(?<=[\q{ab|b}])c/v.exec('xac')), JSON.stringify(/(?<![\q{ab}])c/v.exec('abc')), JSON.stringify(/(?<![\q{ab}])c/v.exec('xbc')));
// CHECK-NEXT: ["c"] ["c"] null null ["c"]
// A lookbehind reads backwards, so there strings sharing a suffix compete and
// the longest must still be tried first. A lookahead inside reads forwards.
print(JSON.stringify(/(?<=([\q{xa|xxa}]))$/v.exec('xxa')), JSON.stringify(/(?<=([\q{a|ba|cba}]))$/v.exec('cba')), JSON.stringify(/(?<=([\q{xa|xxa}]))$/vi.exec('XXA')), JSON.stringify(/(?<=(?=([\q{a|ab}]))a)/v.exec('ab')));
// CHECK-NEXT: ["","xxa"] ["","cba"] ["","XXA"] ["","ab"]
print(JSON.stringify(/[\q{ab|cd}]+/v.exec('abcdab')), JSON.stringify(/^[\q{ab|cd}x]{2,3}$/v.exec('abxcd')), JSON.stringify(/[\q{ab}]*/v.exec('ababx')), JSON.stringify(/[\q{}]*/v.exec('x')), JSON.stringify(/([\q{ab|c}])\1/v.exec('abab')), JSON.stringify(/[\q{ab}]?c/v.exec('c')));
// CHECK-NEXT: ["abcdab"] ["abxcd"] ["abab"] [""] ["abab","ab"] ["c"]
print(JSON.stringify(/[\q{\u{1F600}\u{1F601}|\u{1F602}}]/v.exec('x\u{1F600}\u{1F601}')), JSON.stringify(/^[\q{\u{1F600}\u{1F601}}]$/v.exec('\u{1F600}')), JSON.stringify(/^[\q{\u{1F600}\u{1F601}}]$/vi.exec('\u{1F600}\u{1F601}')));
// CHECK-NEXT: ["😀😁"] null ["😀😁"]
print(JSON.stringify('foobar'.split(/[\q{oo|a}]/v)), JSON.stringify('foo'.replace(/[\q{}]/gv, '-')), /^[\q{abc}]/v.test('abc'), /^[\q{abc}]/v.test('ab'), /[\q{abc}]$/v.test('abc'));
// CHECK-NEXT: ["f","b","r"] "-f-o-o-" true false true

// @@match and @@replace derive "global" and "fullUnicode" from the "flags"
// string, so RegExp-like objects only need to provide "flags". With "v" (or
// "u"), an empty match advances lastIndex by a code point rather than a code
// unit.
function countEmptyMatches(flags) {
  var calls = 0;
  var obj = {
    flags: flags,
    lastIndex: 0,
    exec: function() {
      calls++;
      if (this.lastIndex > 2) return null;
      var r = [''];
      r.index = this.lastIndex;
      return r;
    }
  };
  var matches = RegExp.prototype[Symbol.match].call(obj, '\u{1F600}x').length;
  var replaced = RegExp.prototype[Symbol.replace].call(obj, '\u{1F600}x', '-');
  return matches + ' ' + JSON.stringify(replaced);
}
print(countEmptyMatches('gv'), countEmptyMatches('gu'), countEmptyMatches('g'), countEmptyMatches('v'));
// CHECK-NEXT: 2 "-😀-x" 2 "-😀-x" 3 "-\ud83d-\ude00-x" 1 "-😀x"

// MaybeSimpleCaseFolding applies to single character string alternatives.
print(/[\q{a}]/vi.test('A'), /[a]/vi.test('A'), /[^\q{a}]/vi.test('A'), /[^a]/vi.test('A'), /[\q{ß}]/vi.test('ẞ'), /[^\q{ß}]/vi.test('ẞ'));
// CHECK-NEXT: true true false false true false
