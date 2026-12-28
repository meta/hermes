/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -fno-inline -Xhermes-internal-test-methods -Xjit=force -Xjit-crash-on-error -Xjit-recompile-threshold=64 -Xdump-jitcode=3 %S/../array-sparse-convert.js | %FileCheck --check-prefix=SPEC %s
// REQUIRES: jit
// UNSUPPORTED: handle_san || gc_malloc

// The function access() in ../array-sparse-convert.js has inline code for each
// of its accesses, so that file tests what this code does with a sparse array.
// This checks only that the code is there, with the range test that a sparse
// array fails. The whole sequences are checked by getbyval-inline-emitted.js,
// getbyindex-inline-emitted.js and putbyval-inline-emitted.js.
//
// The inline store is not emitted with MallocGC, and is different when handles
// are sanitized.

// SPEC-LABEL: JIT compilation of FunctionID {{[0-9]+}}, 'access'

// The load with a variable index.
// SPEC: // getByVal r
// SPEC: // Inline fast array load
// SPEC: sub {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: cmp {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: jae [[LOAD:L[0-9]+]]
// SPEC: [[LOAD]]:
// SPEC: // call _jit_get_by_val [indirect]

// The store. It also tests the class flags: indexedStorage must be set, and
// hasIndexLikeProperties, sparseIndexed and frozen clear.
// SPEC: // putByValLoose r
// SPEC: // Inline fast array store
// SPEC: and {{.*}}, 0x20C4
// SPEC-NEXT: cmp {{.*}}, 0x2000
// SPEC-NEXT: jne [[STORE:L[0-9]+]]
// SPEC: sub {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: cmp {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: jae [[STORE]]
// SPEC: [[STORE]]:
// SPEC: // call _jit_put_by_val_loose [indirect]

// The second load with a variable index.
// SPEC: // getByVal r
// SPEC: // Inline fast array load
// SPEC: // call _jit_get_by_val [indirect]

// The load with a constant index.
// SPEC: // getByIdx r{{[0-9]+}}, r{{[0-9]+}}, 1
// SPEC: // Inline fast array load
// SPEC: mov {{.*}}, 1
// SPEC-NEXT: sub {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: cmp {{.*}}, dword ptr {{.*}}
// SPEC-NEXT: jae [[CONST:L[0-9]+]]
// SPEC: [[CONST]]:
// SPEC: // call _jit_get_by_index [indirect]

// The end of the function.
// SPEC-LABEL: JIT compilation of FunctionID
