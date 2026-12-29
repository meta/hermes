/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -verify-ir -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -verify-ir -Xcustom-opt=simplestackpromotion,simplemem2reg,functionanalysis,inlining,lowergeneratorfunction %s | %FileCheck --match-full-lines %s
// RUN: %hermes -verify-ir -Xcustom-opt=functionanalysis,typeinference,lowergeneratorfunction %s | %FileCheck --match-full-lines %s
// RUN: %hermes -verify-ir -Xcustom-opt=scopehoisting %s | %FileCheck --match-full-lines %s

// The passes must not see a generator, except for the two that promote stack
// slots. LowerGeneratorFunction runs before them, also if the pipeline lists it
// later or not at all.

(function () {
  'use strict';

  // Inlining into a generator can lose a `try`.
  const log = [];
  const put = x => { log.push(x); };
  function* catches() {
    put('a');
    try {
      for (let i = 0; i < 2; ++i) { try {} catch (e) {} }
      throw 7;
    } catch (e) { put('caught'); }
  }
  try {
    for (const x of catches()) {}
  } catch (e) {
    put('escaped ' + e);
  }
  print(log.join());
// CHECK: a,caught

  // TypeInference gives the inner function another type for `this` than the
  // outer one.
  function* param(a) { yield a; }
  for (const x of param(1)) print(x);
// CHECK-NEXT: 1

  // ScopeHoisting replaces the scope operand of CreateGeneratorInst, which must
  // be a scope.
  function* closure(a) { let b = a; yield () => b; }
  for (const f of closure(2)) print(f());
// CHECK-NEXT: 2
})();
