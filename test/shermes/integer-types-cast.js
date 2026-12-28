/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -O -Xdump-functions=toNumber -dump-lir %s | %FileCheck --match-full-lines --check-prefix=LIR %s
// RUN: %shermes -typed -O -emit-c -o - %s | %FileCheck --check-prefix=C %s
// RUN: %shermes -typed -O -exec %s | %FileCheck --match-full-lines %s

// There is one runtime check for all numbers. So a cast of a value that can be
// one of two integer types tests for a number once, and does not test for the
// types that fail the cast.

'use strict';

(function main() {
  function toNumber(kind: number, a: number, b: number): number {
    let x: number | void = undefined;
    if (kind > 1) x = a | 0;
    else if (kind > 0) x = b >>> 0;
    return (x: any);
  }
  globalThis.toNumber = toNumber;
})();

// LIR-LABEL:function toNumber({{.*}}
// LIR:{{.*}} = CheckedTypeCastInst (:int32|uint32) {{.*}}: undefined|int32|uint32, type(number)

// C-LABEL:static SHLegacyValue _{{[0-9]+}}_toNumber(SHRuntime *shr) {
// C-NOT:{{^}}}
// C:if (!(_sh_ljs_is_double({{[^()]*}}))) _sh_throw_type_error_ascii

print(globalThis.toNumber(2, -5, 1), globalThis.toNumber(1, 1, -1));
// CHECK:-5 4294967295
try {
  globalThis.toNumber(0, 1, 1);
} catch (e) {
  print(e.name, e.message);
}
// CHECK-NEXT:TypeError Checked cast failed
