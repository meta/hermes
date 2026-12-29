/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -g2 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// A comparison and the branch on its result can be one instruction. An error
// that comes from the comparison has its location, and not that of the branch.

const thrower = {
  valueOf() {
    throw new Error('valueOf');
  },
};

function forLoop(n) {
  for (let i = 0;
       i < n;
       ++i)
    print(i);
}

function ifStatement(a, b) {
  if (
    a >= b
  )
    print('greater');
}

function conditional(a, b) {
  return (
    a ==
      b
  ) ? 1 : 2;
}

// This one throws the error itself.
function noConversion(a) {
  while (
    a < 1
  )
    print('less');
}

function frameOf(fn, ...args) {
  try {
    fn(...args);
  } catch (e) {
    return e.stack.split('\n').find(l => l.includes('at ' + fn.name + ' '))
        .trim();
  }
}

print(frameOf(forLoop, thrower));
// CHECK: at forLoop ({{.*}}cond-branch-stack-location.js:23:8)
print(frameOf(ifStatement, thrower, 1));
// CHECK-NEXT: at ifStatement ({{.*}}cond-branch-stack-location.js:30:5)
print(frameOf(conditional, 1, thrower));
// CHECK-NEXT: at conditional ({{.*}}cond-branch-stack-location.js:37:5)
print(frameOf(noConversion, Symbol()));
// CHECK-NEXT: at noConversion ({{.*}}cond-branch-stack-location.js:45:5)
