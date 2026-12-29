/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// Joining strings, operations on BigInts, and comparing a string with a BigInt
// throw if the result gets too large. The optimizer must not remove them, move
// them out of a try, in front of a condition that skips them, or across
// something that a catch handler can see.

function id(x) { return x; }
let long = 'a';
try { for (;;) long += long; } catch (e) {}
const huge = '0x1' + '0'.repeat(20000);

// Moved down, behind the end of the try.
function returnConcat(f, str) {
  const s = '' + str;
  try { return s + s; } catch (e) { return 'caught'; }
}
function returnShift(f, n) {
  const b = 1n + (n ? 1n : 0n);
  try { return b << 100000000000n; } catch (e) { return 'caught'; }
}
function returnCompare(f, str) {
  const s = '' + str;
  try { return s == 1n; } catch (e) { return 'caught'; }
}
print(returnConcat(id, long), returnConcat(id, 'ab'));
// CHECK: caught abab
print(returnShift(id, 1), returnCompare(id, huge), returnCompare(id, '1'));
// CHECK-NEXT: caught caught true

// Moved up, to the front of the loop.
function loopInTry(f, str) {
  const s = '' + str;
  let r = '';
  for (let i = 0; i < 2; ++i) {
    try { f(s + 12345); r += 'ok '; } catch (e) { r += 'caught '; }
  }
  return r;
}
function loopNotReached(f, n) {
  const b = 1n + (n ? 1n : 0n);
  let r = 0;
  for (let i = 0; i < 3; ++i) {
    if (i > 5) f(b << 100000000000n);
    r += i;
  }
  return r;
}
print(loopInTry(id, long) + loopInTry(id, 'ab'), loopNotReached(id, 1));
// CHECK-NEXT: caught caught ok ok  3

// Moved down across a store.
function sinkBelowStore(f, str, o) {
  const s = '' + str;
  try {
    o.v = 5;
    const u = s + s;
    o.v = 6;
    return u.length;
  } catch (e) {
    return 'caught ' + o.v;
  }
}
print(sinkBelowStore(id, long, {}), sinkBelowStore(id, 'ab', {}));
// CHECK-NEXT: caught 5 4

// The same, but moved to the start of the only block that uses it.
function sinkToOtherBlock(f, str, c, o) {
  const s = '' + str;
  try {
    o.v = 5;
    const u = s + s;
    o.v = 6;
    if (c) {
      f(u);
      return f(u);
    }
  } catch (e) {
    return 'caught ' + o.v;
  }
  return 'not used';
}
print(
  sinkToOtherBlock(id, long, true, {}),
  sinkToOtherBlock(id, 'ab', true, {}),
  sinkToOtherBlock(id, 'ab', false, {}),
);
// CHECK-NEXT: caught 5 abab not used

// Merged into an operation inside another try.
function mergeIntoTry(f, str, suffix) {
  const s = '' + str;
  const t = '' + suffix;
  try {
    const u = s + s;
    try {
      return u + t;
    } catch (e) {
      return 'inner';
    }
  } catch (e) {
    return 'outer';
  }
}
print(mergeIntoTry(id, long, ''), mergeIntoTry(id, 'a', 'b'));
// CHECK-NEXT: outer aab

// Moved down behind another operation that throws.
function firstException(f, str) {
  const s = '' + str;
  const b = 1n + (str ? 1n : 0n);
  try {
    const x = s + s;
    const y = b << 100000000000n;
    return f(x, y);
  } catch (e) {
    return e.message;
  }
}
print(firstException(id, long));
// CHECK-NEXT: String length exceeds limit

// Moved up across a store, because both branches have the same operation.
function hoistAboveStore(f, str, c, o) {
  const s = '' + str;
  o.v = 0;
  try {
    if (c) {
      o.w = s + s;
    } else {
      o.v = 5;
      o.w = s + s;
    }
  } catch (e) {
    return 'caught ' + o.v;
  }
  return o.w;
}
print(
  hoistAboveStore(id, long, false, {}),
  hoistAboveStore(id, 'ab', false, {}),
);
// CHECK-NEXT: caught 5 abab

// The same for the store: it must not be moved up across the operation.
function hoistStore(f, str, c, o) {
  const s = '' + str;
  o.v = 0;
  try {
    if (c) {
      o.v = 5;
      f(1);
    } else {
      const u = s + s;
      o.v = 5;
      f(u);
    }
  } catch (e) {
    return 'caught ' + o.v;
  }
  return o.v;
}
print(hoistStore(id, long, false, {}), hoistStore(id, 'ab', false, {}));
// CHECK-NEXT: caught 0 5

// Moved down to the branch that uses the comparison.
function compareBelowStore(f, str, o) {
  const s = '' + str;
  try {
    o.v = 5;
    const c = s < 1n;
    o.v = 6;
    if (c) return 'less';
  } catch (e) {
    return 'caught ' + o.v;
  }
  return 'not less';
}
print(compareBelowStore(id, huge, {}), compareBelowStore(id, '0', {}));
// CHECK-NEXT: caught 5 less

// Removed, because the result is not used.
function unused(f, str) {
  const s = '' + str;
  try { s + s; } catch (e) { return 'caught'; }
  return 'not caught';
}
print(unused(id, long), unused(id, 'ab'));
// CHECK-NEXT: caught not caught

// Written directly into the variable that the handler reads, before the
// operation that throws.
function concat(f, x, str) {
  let r = 1;
  let u;
  const s = '' + str;
  try {
    const t = f(x);
    u = s + s;
    r = t;
  } catch (e) {
    return r;
  }
  return u.length;
}
function shift(f, x, n) {
  let r = 1;
  let u;
  const b = 1n + (n ? 1n : 0n);
  try {
    const t = f(x);
    u = b << 100000000000n;
    r = t;
  } catch (e) {
    return r;
  }
  return Number(u);
}
function compare(f, x, str) {
  let r = 1;
  let u;
  const s = '' + str;
  try {
    const t = f(x);
    u = s == 1n;
    r = t;
  } catch (e) {
    return r;
  }
  return u;
}
print(concat(id, 21, long), concat(id, 21, 'ab'));
// CHECK-NEXT: 1 4
print(shift(id, 21, true), compare(id, 21, huge), compare(id, 21, '1'));
// CHECK-NEXT: 1 1 true

// The same operation again. The second one throws too, unless the first one is
// always executed before it and did not throw.
function twice(f, str) {
  const s = '' + str;
  let r = '';
  try { r += f(s + 1).length; } catch (e) { r += 'caught '; }
  try { r += f(s + 1).length; } catch (e) { r += 'caught'; }
  return r;
}
function inBranch(f, str, c) {
  const s = '' + str;
  let r = 'none ';
  try { if (c) r = f(s + 1).length; } catch (e) { r = 'caught '; }
  try { return r + f(s + 1).length; } catch (e) { return r + 'caught'; }
}
print(twice(id, long), twice(id, 'ab'));
// CHECK-NEXT: caught caught 33
print(inBranch(id, long, true), inBranch(id, long, false), inBranch(id, 'ab', true));
// CHECK-NEXT: caught caught none caught 6
