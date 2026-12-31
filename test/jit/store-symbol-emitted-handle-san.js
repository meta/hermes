/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit -Xjit-threshold=4 -Xjit-crash-on-error -Xdump-jitcode=3 %s | %FileCheck --check-prefixes=SPEC,%jit_arch_prefix-%hv-mode %s
// REQUIRES: jit
// REQUIRES: handle_san
// UNSUPPORTED: gc_malloc

// With the handle sanitizer, the inline tiers for properties and elements still
// encode a symbol inline. The other tests of the emitted encode do not run there,
// and test/jit/store-symbol.js, which reads the symbols back, passes too if the
// runtime helper stores them. With 64-bit heap values there is nothing to encode.

function setProp(o, v) {
  o.p = v;
}
function setElem(a, i, v) {
  a[i] = v;
}

var o = {p: 0};
var a = [0, 0, 0, 0];
for (var i = 0; i < 20; ++i) {
  setProp(o, Symbol('prop ' + i));
  setElem(a, i & 3, Symbol('elem ' + i));
}

// SPEC: JIT compilation of FunctionID {{[0-9]+}}, 'setProp'
// X86-HV32: // Encode the value as a SmallHermesValue
// X86-HV32: jb [[SYM:L[0-9]+]]
// X86-HV32: {{^}}[[SYM]]:
// X86-HV32-NEXT: mov {{.*}}
// X86-HV32-NEXT: shl {{.*}}, 3
// X86-HV32-NEXT: or {{.*}}, 5
// X86-BOXED: // Encode the value as a SmallHermesValue
// X86-BOXED: jb [[SYM:L[0-9]+]]
// X86-BOXED: {{^}}[[SYM]]:
// X86-BOXED-NEXT: mov {{.*}}
// X86-BOXED-NEXT: shl {{.*}}, 3
// X86-BOXED-NEXT: or {{.*}}, 5
// ARM64-HV32: // Encode the value as a SmallHermesValue
// ARM64-HV32: b.lo [[SYM:L[0-9]+]]
// ARM64-HV32: {{^}}[[SYM]]:
// ARM64-HV32-NEXT: mov {{.*}}
// ARM64-HV32-NEXT: lsl {{.*}}, 3
// ARM64-HV32-NEXT: add {{.*}}, 5
// ARM64-BOXED: // Encode the value as a SmallHermesValue
// ARM64-BOXED: b.lo [[SYM:L[0-9]+]]
// ARM64-BOXED: {{^}}[[SYM]]:
// ARM64-BOXED-NEXT: mov {{.*}}
// ARM64-BOXED-NEXT: lsl {{.*}}, 3
// ARM64-BOXED-NEXT: add {{.*}}, 5

// SPEC: JIT compilation of FunctionID {{[0-9]+}}, 'setElem'
// X86-HV32: // Encode the value as a SmallHermesValue
// X86-HV32: jb [[SYM:L[0-9]+]]
// X86-HV32: {{^}}[[SYM]]:
// X86-HV32-NEXT: mov {{.*}}
// X86-HV32-NEXT: shl {{.*}}, 3
// X86-HV32-NEXT: or {{.*}}, 5
// X86-BOXED: // Encode the value as a SmallHermesValue
// X86-BOXED: jb [[SYM:L[0-9]+]]
// X86-BOXED: {{^}}[[SYM]]:
// X86-BOXED-NEXT: mov {{.*}}
// X86-BOXED-NEXT: shl {{.*}}, 3
// X86-BOXED-NEXT: or {{.*}}, 5
// ARM64-HV32: // Encode the value as a SmallHermesValue
// ARM64-HV32: b.lo [[SYM:L[0-9]+]]
// ARM64-HV32: {{^}}[[SYM]]:
// ARM64-HV32-NEXT: mov {{.*}}
// ARM64-HV32-NEXT: lsl {{.*}}, 3
// ARM64-HV32-NEXT: add {{.*}}, 5
// ARM64-BOXED: // Encode the value as a SmallHermesValue
// ARM64-BOXED: b.lo [[SYM:L[0-9]+]]
// ARM64-BOXED: {{^}}[[SYM]]:
// ARM64-BOXED-NEXT: mov {{.*}}
// ARM64-BOXED-NEXT: lsl {{.*}}, 3
// ARM64-BOXED-NEXT: add {{.*}}, 5
