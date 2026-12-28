/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xjit=off %s > %t.int
// RUN: %hermes -emit-async-break-check -Xjit=force -Xjit-crash-on-error %s > %t.jit && diff %t.int %t.jit
// RUN: %hermes -O0 -emit-async-break-check -Xjit=force -Xjit-crash-on-error %s > %t.jit0 && diff %t.int %t.jit0
// RUN: %hermes -time-limit=1000000 -Xjit=force -Xjit-crash-on-error -Xjit-emit-type-asserts %s > %t.limit && diff %t.int %t.limit
// RUN: %FileCheck --match-full-lines %s < %t.int
// REQUIRES: jit

// While no async break is requested, a function with AsyncBreakCheck does the
// same as one without it. The checks sit before the last instruction of the
// entry block and of every loop header, so the functions below have values in
// registers there: loop variables, a condition, a return value, and values
// that a handler reads after an exception.

function add3(a, b, c) {
  return a + b * c;
}

function nested(n) {
  var sum = 0, str = "";
  for (var i = 0; i < n; ++i) {
    for (var j = i; j > 0; j >>= 1) {
      sum += (i ^ j) * 0.5;
    }
    if (i % 7 == 0)
      str += i;
  }
  return sum + str;
}

function doWhile(n) {
  var a = 1, b = 1, t;
  do {
    t = a + b;
    a = b;
    b = t;
  } while (--n > 0);
  return a;
}

function fact(n) {
  return n < 2 ? 1 : n * fact(n - 1);
}

function handler(n) {
  var last = "none";
  for (var i = 0; ; ++i) {
    try {
      last = "i" + i;
      while (true) {
        if (i == n)
          throw last;
        break;
      }
    } catch (e) {
      return e + last;
    }
  }
}

function* gen(n) {
  while (n > 0)
    yield n--;
}

print(add3(1, 2, 3), add3("a", 2, 3));
// CHECK: 7 a6
print(nested(30));
// CHECK-NEXT: 814.507142128
print(doWhile(20));
// CHECK-NEXT: 10946
print(fact(10));
// CHECK-NEXT: 3628800
print(handler(5));
// CHECK-NEXT: i5i5
print([...gen(4)].join());
// CHECK-NEXT: 4,3,2,1
