/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Errors of DirectBCGen that differ from IRGen's at -O0 on purpose.

// RUN: %hermes -Od -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --match-full-lines --check-prefixes=CHECK,DIRECT %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s

// The fast paths for x.call(...) and x.apply(y, arguments) call x directly, so
// the error is the one for any other call. The optimizer creates the same paths.
Number.prototype.call = Function.prototype.call;
Number.prototype.apply = Function.prototype.apply;
(function (x) {
  try {
    x.call(1, 2);
  } catch (e) {
    print("call:", e.message);
  }
// CHECK-LABEL: call: 5 is not a function
  try {
    x.apply(1, arguments);
  } catch (e) {
    print("apply:", e.message);
  }
// CHECK-NEXT: apply: 5 is not a function
})(5);

// Destructuring null or undefined fails before any property is read. IRGen
// reports the failed read of the first property instead.
(function (x) {
  try {
    var { a } = x;
  } catch (e) {
    print("destructure:", e.message);
  }
// DIRECT-NEXT: destructure: Cannot destructure 'undefined' or 'null'.
})(null);

// In a loop or a switch, a TDZ violation is a runtime error, as in the spec.
// IRGen refuses to compile the program.
(function () {
  try {
    while (a) {}
  } catch (e) {
    print("loop:", e.name);
  }
// DIRECT-NEXT: loop: ReferenceError
  let a;
})();
(function (x) {
  try {
    switch (x) {
      case 1:
        a;
    }
  } catch (e) {
    print("switch:", e.name);
  }
// DIRECT-NEXT: switch: ReferenceError
  let a;
})(1);
