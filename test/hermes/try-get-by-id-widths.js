/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -direct-eval=0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Od -dump-bytecode %s | %FileCheck --check-prefix=CHKBC %s

// Read more than 65536 undeclared globals in one program. The index of the name
// has 8, 16 or 32 bits. test/jit/try-get-by-id-widths.js runs this too. Only the
// instruction with 8 bits is in the bytecode of this file, the others are in the
// code of the eval.

var count = 70000;
var functions = [];
for (var i = 0; i < count; i += 100) {
  var names = Array.from({length: 100}, (_, j) => 'global' + (i + j));
  functions.push('() => [' + names.join() + '], () => ' + names[7]);
}
functions = (0, eval)('[' + functions.join() + ']');
// CHKBC: TryGetByIdShort {{.*}}, "eval"

for (var i = 0; i < count; ++i)
  globalThis['global' + i] = i;
var values = functions.flatMap(f => f());
print(values.length, values.filter(v => typeof v === 'number').length);
// CHECK: 70700 70700
print(new Set(values).size, values[0], values[100], values[70699]);
// CHECK-NEXT: 70000 0 7 69907

for (var i = 0; i < count; ++i)
  delete globalThis['global' + i];
var errors = functions.map(f => {
  try {
    f();
  } catch (e) {
    return String(e);
  }
});
print(new Set(errors).size, errors[0], errors[1399]);
// CHECK-NEXT: 1400 ReferenceError: Property 'global0' doesn't exist ReferenceError: Property 'global69907' doesn't exist
