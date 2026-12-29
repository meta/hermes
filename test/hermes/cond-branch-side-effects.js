/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// A comparison can call functions. What comes between it and a branch on its
// result still happens after that.

(function () {
  var log = [];
  var captured = 0;
  var object = {x: 0};

  // An object whose conversion to a number changes everything it can.
  function changer(value) {
    return {
      valueOf: function () {
        log.push("valueOf");
        ++captured;
        ++object.x;
        return value;
      },
    };
  }

  function readProperty(a, b) {
    "noinline";
    var less = a < b;
    var x = object.x;
    var res = 5;
    if (less)
      res = "less";
    return [x, res];
  }

  function readVariable(a, b) {
    "noinline";
    var less = a < b;
    var x = captured;
    var res = 5;
    if (less)
      res = "less";
    return [x, res];
  }

  function call(a, b) {
    "noinline";
    var less = a >= b;
    log.push("call");
    var res = 5;
    if (less)
      res = "greater or equal";
    return res;
  }

  // The branch is in another block.
  function otherBlock(a, b, c) {
    "noinline";
    var less = a < b;
    if (c)
      log.push("other block");
    return less ? "less" : 5;
  }

  // Only constants are between the two.
  function constants(a, b) {
    "noinline";
    var res = 5;
    var res2 = "s";
    if (a < b) {
      res = captured;
      res2 = object.x;
    }
    return [res, res2];
  }

  print(readProperty(changer(1), 2), readProperty(3, changer(2)));
// CHECK: 1,less 2,5
  print(readVariable(changer(1), 2), readVariable(3, changer(2)));
// CHECK-NEXT: 3,less 4,5
  print(call(changer(1), 2), call(2, changer(1)));
// CHECK-NEXT: 5 greater or equal
  print(otherBlock(changer(1), 2, true), otherBlock(3, changer(2), false));
// CHECK-NEXT: less 5
  print(constants(changer(1), 2), constants(2, changer(1)));
// CHECK-NEXT: 9,9 5,s
  print(log.join());
// CHECK-NEXT: valueOf,valueOf,valueOf,valueOf,valueOf,call,valueOf,call,valueOf,other block,valueOf,valueOf,valueOf

  // The result of the comparison is used by more than the branch.
  function usedTwice(a, b) {
    "noinline";
    var less = a < b;
    var res = 5;
    if (less)
      res = 6;
    return [less, res];
  }
  print(usedTwice(1, 2), usedTwice(2, 1));
// CHECK-NEXT: true,6 false,5

  try {
    constants(1n, Symbol());
  } catch (e) {
    print(e.name);
  }
// CHECK-NEXT: TypeError
})();
