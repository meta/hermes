/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -non-strict -O0 %s | %FileCheck %s --match-full-lines
// RUN: %hermes -non-strict -O %s | %FileCheck %s --match-full-lines
// RUN: %hermes -non-strict -Od %s | %FileCheck %s --match-full-lines
// RUN: echo 'var a; (a!) = () => {}; print([a.name, 1]); a! = () => {}; print(a.name); (a as any) = () => {}; print([a.name, 1]);' | %hermes -transform-ts - | %FileCheck %s --match-full-lines --check-prefix=TS
// RUN: echo 'function f<T>(): void { let a: any; (a) = () => {}; print(JSON.stringify(a.name)); a = () => {}; print(a.name); } f<number>();' | %hermes -typed - | %FileCheck %s --match-full-lines --check-prefix=GENERIC

// GENERIC: ""
// GENERIC-NEXT: a
// TS: ,1
// TS-NEXT: a
// TS-NEXT: ,1

// An anonymous function doesn't get the name of a variable in parentheses, and
// only `=`, `&&=`, `||=` and `??=` give it a name.
function names(...functions) {
  print(JSON.stringify(functions.map(f => f.name)));
}

var a, b, c;
(a) = function () {};
b = function () {};
names(a, b);
// CHECK: ["","b"]

(function () {
  var a, b, c, d;
  (a) = () => {};
  (b) = c = class {};
  c = (d) = class {};
  names(a, b, d);
// CHECK-NEXT: ["","c",""]
  let e, f, g;
  (e) ??= () => {};
  f ??= () => {};
  (g) ||= class {};
  names(e, f, g);
// CHECK-NEXT: ["","f",""]
  [(a) = () => {}, b = () => {}] = [];
  ({c: (c) = () => {}, d = () => {}} = {});
  names(a, b, c, d);
// CHECK-NEXT: ["","b","","d"]
  ({['x']: (a) = () => {}, y: b = () => {}, ...c} = {});
  names(a, b);
// CHECK-NEXT: ["","b"]
})();

(function ({} = class { static { names(this); } }, a = () => {}) {
  names(a);
})();
// CHECK-NEXT: [""]
// CHECK-NEXT: ["a"]

// Long chains of assignments are compiled in another way.
eval('a = '.repeat(100) + '(b) = () => {}');
names(b);
// CHECK-NEXT: [""]
eval('(a) = '.repeat(100) + 'b = () => {}');
names(b);
// CHECK-NEXT: ["b"]

with ({a: 1, b: 2}) {
  (a) = () => {};
  b = () => {};
  names(a, b);
// CHECK-NEXT: ["","b"]
}

Function.prototype.toString = function () {
  return JSON.stringify(this.name);
};
a = '';
print(a += function () {});
// CHECK-NEXT: ""
