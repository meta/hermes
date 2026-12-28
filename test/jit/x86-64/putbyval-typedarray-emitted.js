/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=64 -Xdump-jitcode=3 %s | %FileCheck --check-prefix=SPEC %s
// REQUIRES: jit
// UNSUPPORTED: handle_san

// The guards of the inline typed array store on x86-64. There is nothing between
// the check of the kind and the conversion of the value: the class flags are not
// checked, because a typed array cannot have index-like properties, and cannot
// be frozen while it has elements.

function taStoreI32(ta, i, v) {
  ta[i] = v;
}

var ta = new Int32Array(4);
for (var i = 0; i < 100; ++i)
  taStoreI32(ta, i & 3, i);
print(ta.join());

// SPEC: JIT compilation of FunctionID {{[0-9]+}}, 'taStoreI32' (version 2)
// SPEC: // Inline typed array store (kind 39)
// SPEC: cmp {{.*}}, 0xFFFFFFFFFFFFFFFF
// SPEC-NEXT: jne [[SLOW:L[0-9]+]]
// SPEC: cmp byte ptr {{.*}}, 0x27
// SPEC-NEXT: jne {{L[0-9]+}}
// The value.
// SPEC-NEXT: vcvttsd2si [[VAL:r[a-z0-9]+]], {{xmm[0-9]+}}
// SPEC-NEXT: mov [[MIN:r[a-z0-9]+]], 0x8000000000000000
// SPEC-NEXT: cmp [[VAL]], [[MIN]]
// SPEC-NEXT: je [[SLOW]]
// The key.
// SPEC-NEXT: vcvttsd2si
// SPEC: vucomisd
// SPEC-NEXT: jne [[SLOW]]
// SPEC-NEXT: jp [[SLOW]]
// The length, and then the buffer.
// SPEC-NEXT: cmp {{.*}}, dword ptr
// SPEC-NEXT: jae [[SLOW]]
// SPEC: test [[DATA:r[a-z0-9]+]], [[DATA]]
// SPEC-NEXT: jz [[SLOW]]
// SPEC: 96,97,98,99
