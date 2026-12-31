/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermes -typed -Xes6-block-scoping=false %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %hermesc -typed -Xes6-block-scoping=false -dump-ir %s 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! %shermes -typed -Xes6-block-scoping=false -exec %s 2>&1) | %FileCheck --match-full-lines --check-prefix=SH %s
// RUN: %hermes -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=UNTYPED %s

// Block scoping can't be disabled in typed mode.

const fns = [];
for (let i = 0; i < 2; ++i)
  fns.push(() => i);
print(fns[0](), fns[1]());
// CHECK:-Xes6-block-scoping=false does not work with -typed
// SH:error: -Xes6-block-scoping=false is incompatible with typed mode
// UNTYPED:2 2
