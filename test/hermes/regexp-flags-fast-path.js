/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: LC_ALL=en_US.UTF-8 %hermes -non-strict -O -target=HBC %s | %FileCheck --match-full-lines %s

// RegExp.prototype[@@match] and [@@replace] read the receiver's flags from
// the [[OriginalFlags]] slot when nothing observable has been changed. Every
// modification that the spec's ToString(Get(rx, "flags")) would observe must
// disable that fast path.

print('RegExp flags fast path');
// CHECK-LABEL: RegExp flags fast path

var flagsDesc = Object.getOwnPropertyDescriptor(RegExp.prototype, 'flags');
var globalDesc = Object.getOwnPropertyDescriptor(RegExp.prototype, 'global');
var unicodeDesc = Object.getOwnPropertyDescriptor(RegExp.prototype, 'unicode');

// Note: every case below keeps "g" consistent with a regexp that actually
// advances lastIndex, because a receiver whose flags claim "g" while its exec
// never advances loops forever by spec.
function run() {
  // Global regexp: without "g" in the flags, @@match returns the single exec
  // result instead of all matches.
  var m = /b/g[Symbol.match]('abcb');
  // Non-unicode global regexp: with "u" in the flags, an empty match advances
  // by a code point, so replace inserts one separator fewer.
  var r = /(?:)/g[Symbol.replace]('\u{1F600}', '-');
  return JSON.stringify(m) + ' ' + r.length;
}

print(run());
// CHECK-NEXT: ["b","b"] 5

// 1. An own "flags" property on the instance shadows the accessor.
var own = /b/g;
Object.defineProperty(own, 'flags', { value: '' });
print(JSON.stringify(own[Symbol.match]('abcb')));
// CHECK-NEXT: ["b"]
var own2 = /(?:)/g;
Object.defineProperty(own2, 'flags', { value: 'gu' });
print(own2[Symbol.replace]('\u{1F600}', '-').length);
// CHECK-NEXT: 4

// 2. Redefining RegExp.prototype.flags is observed by plain regexps.
Object.defineProperty(RegExp.prototype, 'flags', {
  get: function() { return 'gu'; }, configurable: true
});
print(run());
// CHECK-NEXT: ["b","b"] 4
Object.defineProperty(RegExp.prototype, 'flags', {
  get: function() { return ''; }, configurable: true
});
print(run());
// CHECK-NEXT: ["b"] 3
Object.defineProperty(RegExp.prototype, 'flags', flagsDesc);
print(run());
// CHECK-NEXT: ["b","b"] 5

// 3. Redefining one of the flag getters that the "flags" accessor reads is
//    observed as well.
Object.defineProperty(RegExp.prototype, 'global', {
  get: function() { return false; }, configurable: true
});
print(run());
// CHECK-NEXT: ["b"] 3
Object.defineProperty(RegExp.prototype, 'global', globalDesc);
Object.defineProperty(RegExp.prototype, 'unicode', {
  get: function() { return true; }, configurable: true
});
print(run());
// CHECK-NEXT: ["b","b"] 4
Object.defineProperty(RegExp.prototype, 'unicode', unicodeDesc);
print(run());
// CHECK-NEXT: ["b","b"] 5

// 4. A regexp whose prototype is not RegExp.prototype reads through its own
//    chain.
var custom = /b/g;
Object.setPrototypeOf(custom, {
  __proto__: RegExp.prototype,
  get flags() { return ''; }
});
print(JSON.stringify(custom[Symbol.match]('abcb')));
// CHECK-NEXT: ["b"]

// 5. Getters that throw are propagated for plain regexps too.
Object.defineProperty(RegExp.prototype, 'flags', {
  get: function() { throw new Error('flags getter'); }, configurable: true
});
try { /b/g[Symbol.match]('b'); } catch (e) { print(e.message); }
// CHECK-NEXT: flags getter
Object.defineProperty(RegExp.prototype, 'flags', flagsDesc);
print(run());
// CHECK-NEXT: ["b","b"] 5
