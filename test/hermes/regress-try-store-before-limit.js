/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xlegacy-mem2reg %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// Joining two strings throws if the result is too long. A store before that must
// be visible to the handler, even if another store follows.

function id(x) { return x; }

function local(h, str) {
  let r = 1;
  let u;
  const s = '' + str;
  try {
    r = h(5);
    u = s + s;
    r = 6;
  } catch (e) {
    return r;
  }
  return u.length;
}

// The same for a comparison that creates a large BigInt.
function compare(h, str) {
  let r = 1;
  let u;
  const s = '' + str;
  try {
    r = h(5);
    u = s < 1n;
    r = 6;
  } catch (e) {
    return r;
  }
  return u;
}

// The same for captured variables. Nothing else between the two stores to `r`
// may have a side effect, or the first one stays for that reason.
function captured(h, str, o) {
  let r = 1;
  let u;
  const s = '' + str;
  o.get = function () { return r; };
  o.getU = function () { return u; };
  const five = h(5);
  r = five;
  u = s + s;
  r = 6;
}

let long = 'a';
try { for (;;) long += long; } catch (e) {}

print(local(id, long), local(id, 'ab'));
// CHECK: 5 4

const huge = '0x1' + '0'.repeat(20000);
print(compare(id, huge), compare(id, '0'));
// CHECK-NEXT: 5 true

const o = {};
try { captured(id, long, o); } catch (e) { print(e.name, o.get()); }
// CHECK-NEXT: RangeError 5
captured(id, 'ab', o);
print(o.getU(), o.get());
// CHECK-NEXT: abab 6
