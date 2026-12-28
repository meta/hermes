/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -Xes6-block-scoping %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -Xes6-block-scoping -exec %s | %FileCheck --match-full-lines %s

// Searches of regexps that have a required literal (a string every match
// consumes; the search rejects an input that lacks it before running the
// matcher). Every expected value below is the spec result.

function show(m) {
  return m === null ? 'null' : JSON.stringify(m) + '@' + m.index;
}

function main() {
  // re17 of Octane RegExp, literal "\/Qngr(.
  const re17 = /(^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\"/g;
  // 2054 units (10 pieces of 23, 76 of 24) with every piece of the literal
  // but never all of it.
  let big = '';
  for (let i = 0; i < 86; ++i) big += '<a href="\\/Qng">x' + i + '</a>(';
  print(big.length, big.replace(re17, '') === big);
  // CHECK: 2054 true
  const hit = 'a"\\/Qngr(42)\\/"b';
  re17.lastIndex = 0;
  print(show(re17.exec(hit)), hit.replace(re17, ''));
  // CHECK-NEXT: ["a\"\\/Qngr(42)\\/\"","a","42"]@0 b
  // The literal is there but the character before it is a backslash.
  re17.lastIndex = 0;
  print(show(re17.exec('\\"\\/Qngr(1)\\/"')));
  // CHECK-NEXT: null

  // The literal abc at the start, in the middle and at the end of the
  // pattern.
  print(show(/abc[0-9]/.exec('x1abc2y')), show(/abc[0-9]/.exec('abcx')));
  // CHECK-NEXT: ["abc2"]@2 null
  const mid = /[0-9]abc[0-9]/;
  print(show(mid.exec('x1abc2y')), show(mid.exec('xabc2')));
  // CHECK-NEXT: ["1abc2"]@1 null
  print(show(/[0-9]abc/.exec('x1abc2y')), show(/[0-9]abc/.exec('1ab')));
  // CHECK-NEXT: ["1abc"]@1 null

  // The literal only inside the match, and a later occurrence after a failed
  // attempt on an earlier one that overlaps it.
  print(show(/a(?:bcd)+e/.exec('zzabcdbcde')));
  // CHECK-NEXT: ["abcdbcde"]@2
  print(show(/abcd[0-9]/.exec('abcabcdabcd7')));
  // CHECK-NEXT: ["abcd7"]@7

  // The literal first at the very end of the input.
  print(show(/[0-9]+xyz/.exec('123xyz')), show(/xyz/.exec('aaxyz')));
  // CHECK-NEXT: ["123xyz"]@0 ["xyz"]@2
  print(show(/xyz/.exec('aaxy')));
  // CHECK-NEXT: null

  // lastIndex before, at and past the literal.
  const g = /abc/g;
  for (const li of [1, 2, 3]) {
    g.lastIndex = li;
    print(li, show(g.exec('xxabc')), g.lastIndex);
  }
  // CHECK-NEXT: 1 ["abc"]@2 5
  // CHECK-NEXT: 2 ["abc"]@2 5
  // CHECK-NEXT: 3 null 0
  const y = /abc/y;
  for (const li of [1, 2, 3]) {
    y.lastIndex = li;
    print(li, show(y.exec('xxabc')), y.lastIndex);
  }
  // CHECK-NEXT: 1 null 0
  // CHECK-NEXT: 2 ["abc"]@2 5
  // CHECK-NEXT: 3 null 0
  // A sticky regexp in a loop: every match must still be found.
  const ys = /ab/y;
  let count = 0;
  while (ys.test('ababab')) ++count;
  print(count);
  // CHECK-NEXT: 3

  // A lookbehind that reads before lastIndex: the literal is what follows.
  const lb = /(?<=abc)de/g;
  lb.lastIndex = 3;
  print(show(lb.exec('abcde')));
  // CHECK-NEXT: ["de"]@3
  const lbx = /(?<=abcd)x/g;
  lbx.lastIndex = 4;
  print(show(lbx.exec('abcdx')), show(/(?<=abcd)x/.exec('abcx')));
  // CHECK-NEXT: ["x"]@4 null

  // Anchored regexps.
  print(show(/^abc/.exec('abcd')), show(/^abc/.exec('xabc')));
  // CHECK-NEXT: ["abc"]@0 null
  print(show(/^abc/m.exec('x\nabc')), show(/abc$/.exec('xabc')));
  // CHECK-NEXT: ["abc"]@2 ["abc"]@1

  // ASCII subjects (8-bit path) and non-ASCII subjects (16-bit path).
  print(show(/bc[0-9]/.exec('abc1')), show(/bc[0-9]/.exec('ébc1')));
  // CHECK-NEXT: ["bc1"]@1 ["bc1"]@1
  print(show(/bc[0-9]/.exec('ébc')), show(/abcéde/.exec('xabcéde')));
  // CHECK-NEXT: null ["abcéde"]@1

  // /u with surrogate pairs.
  print(
    show(/\u{1F600}abc/u.exec('x\u{1F600}abc')),
    show(/.abc/u.exec('\u{1F600}abc')),
  );
  // CHECK-NEXT: ["😀abc"]@1 ["😀abc"]@0
  print(show(/abc/u.exec('\u{1F600}abc')), show(/abc/u.exec('\u{1F600}ab')));
  // CHECK-NEXT: ["abc"]@2 null

  // split, replace and matchAll.
  print(
    JSON.stringify('a1abc2abc3'.split(/abc/)),
    JSON.stringify('hello'.split(/abc/)),
  );
  // CHECK-NEXT: ["a1","2","3"] ["hello"]
  print('xabcyabcz'.replace(/abc/g, '-'), 'xyz'.replace(/abc/g, '-'));
  // CHECK-NEXT: x-y-z xyz
  const all = [...'abc1abc2'.matchAll(/abc([0-9])/g)];
  print(JSON.stringify(all.map(m => m[1] + '@' + m.index)));
  // CHECK-NEXT: ["1@0","2@4"]
}

main();
