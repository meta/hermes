/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -Xenable-tdz -O -Xdump-functions=get -dump-lir %s | %FileCheck --match-full-lines --check-prefix=LIR %s
// RUN: %shermes -Xenable-tdz -O -emit-c -o - %s | %FileCheck --check-prefix=C %s
// RUN: %shermes -Xenable-tdz -O -exec %s | %FileCheck --match-full-lines %s

// There is one runtime check for all numbers. So the TDZ check of a variable
// that can hold one of two integer types tests for a number once.

'use strict';

(function main() {
  globalThis.setSigned = function (a) { x = a | 0; };
  globalThis.setUnsigned = function (a) { x = a >>> 0; };
  globalThis.get = function get() { return x; };
  try {
    globalThis.get();
  } catch (e) {
    print(e.name);
  }
  // CHECK:ReferenceError
  let x = 1;
})();

// LIR-LABEL:function get({{.*}}
// LIR:{{.*}} = ThrowIfInst (:int32|uint32) {{.*}}: empty|int32|uint32, type(empty)

// C-LABEL:static SHLegacyValue _{{[0-9]+}}_get(SHRuntime *shr) {
// C-NOT:{{^}}}
// C:if (!(_sh_ljs_is_double({{[^()]*}}))) _sh_throw_empty

globalThis.setSigned(-1);
print(globalThis.get());
// CHECK-NEXT:-1
globalThis.setUnsigned(-1);
print(globalThis.get());
// CHECK-NEXT:4294967295
