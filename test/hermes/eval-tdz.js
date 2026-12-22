/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --check-prefix=TDZ --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping -Xenable-tdz %s | %FileCheck --check-prefix=TDZ --match-full-lines %s
// RUN: %hermes -O0 -Xes6-block-scoping %s | %FileCheck --check-prefix=NOTDZ --match-full-lines %s

let directRuntimeErr = "none";
try {
  eval("(function() { const f = () => x; f(); let x = 1; })()");
} catch (e) {
  directRuntimeErr = e.name;
}
print("directRuntime:", directRuntimeErr);
// TDZ: directRuntime: ReferenceError
// NOTDZ: directRuntime: none

let indirectRuntimeErr = "none";
try {
  (0, eval)("(function() { const f = () => y; f(); const y = 2; })()");
} catch (e) {
  indirectRuntimeErr = e.name;
}
print("indirectRuntime:", indirectRuntimeErr);
// TDZ: indirectRuntime: ReferenceError
// NOTDZ: indirectRuntime: none

let directStaticErr = "none";
try {
  eval("{ x; let x = 1; }");
} catch (e) {
  directStaticErr = e.name + ":" + (e.message.indexOf("TDZ") >= 0);
}
print("directStatic:", directStaticErr);
// TDZ: directStatic: SyntaxError:true
// NOTDZ: directStatic: none
