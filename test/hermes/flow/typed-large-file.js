/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Pad the file to more than 64 KB.
// RUN: cat %s > %t.js && printf '// %070000d\n' 0 >> %t.js
// RUN: %hermes -typed -O0 %t.js | %FileCheck --match-full-lines %s
// RUN: %hermes -typed -Og %t.js | %FileCheck --match-full-lines %s
// RUN: (! %hermes -typed -lazy %s 2>&1) | %FileCheck --match-full-lines --check-prefix=LAZY %s

// Large files are compiled lazily by default without optimization. Typed mode
// does not support that, so it compiles them eagerly.

'use strict';

// The body has more than 160 bytes. By default, shorter functions are not lazy.
function sum(values: number[]): number {
  let result: number = 0;
  for (let i: number = 0; i < values.length; ++i) {
    const value: number = values[i];
    result = result + value;
  }
  print('sum', result);
  return result;
}

print(sum([1, 2, 3]) * 2);

// CHECK:sum 6
// CHECK-NEXT:12

// LAZY:{{.*}}-lazy does not work with -typed{{.*}}
