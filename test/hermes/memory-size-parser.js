/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -gc-max-heap=1M %s
// RUN: %hermes -O -gc-max-heap=2M %s
// RUN: %hermes -O -gc-max-heap=2Mib %s
// RUN: %hermes -O -gc-max-heap=2Kib %s
// RUN: %hermes -O -gc-max-heap=2KiB %s
// RUN: %hermes -O -gc-max-heap=2KB %s
// RUN: %hermes -O -gc-max-heap=2G %s
// RUN: ! %hermes -O -gc-max-heap=2Mg %s
// RUN: ! %hermes -O -gc-max-heap=2Miib %s
// RUN: ! %hermes -O -gc-max-heap=2i %s
// RUN: ! %hermes -O -gc-max-heap=2Ki %s

// RUN: (! %hermes -O -gc-max-heap=17592186044416G %s 2>&1 ) | %FileCheck --check-prefix=LARGE %s
// RUN: (! %hermes -O -gc-max-heap=18446744073709551616 %s 2>&1 ) | %FileCheck --check-prefix=LARGE %s
// LARGE: Memory size is too large
// RUN: (! %hermes -O -gc-max-heap=-1 %s 2>&1 ) | %FileCheck --check-prefix=INVALID %s
// RUN: (! %hermes -O -gc-max-heap=-5M %s 2>&1 ) | %FileCheck --check-prefix=INVALID %s
// RUN: (! %hermes -O "-gc-max-heap= 2M" %s 2>&1 ) | %FileCheck --check-prefix=INVALID %s
// INVALID: value invalid for file size argument
