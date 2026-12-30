/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// The first of these flags turns off a warning that users can't fix, and the
// generated code relies on the others. So the C compiler must get them, also if
// CFLAGS replace the default flags. Compiling can fail with CFLAGS, because they
// also replace the include paths.

// RUN: %shermes -v -c -o %t.o %s 2>&1 | %FileCheck %s
// RUN: %shermes -v -c -Wc,-Wtautological-compare -o %t.o %s 2>&1 | %FileCheck --check-prefix=WC %s
// RUN: (env CFLAGS=-DFROM_CFLAGS %shermes -v -c -o %t.o %s || true) 2>&1 | %FileCheck --check-prefix=CFLAGS %s

// CHECK: -Wno-tautological-compare -fno-strict-aliasing -fno-strict-overflow -ffp-contract=off
// CFLAGS: -Wno-tautological-compare -fno-strict-aliasing -fno-strict-overflow -ffp-contract=off -DFROM_CFLAGS
// WC: -Wno-tautological-compare {{.*}} -Wtautological-compare

print("ok");
