/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -lazy %s 2>&1 | %FileCheck %s --match-full-lines

// The directives of a function don't include those of the code around it. If
// they did, there would be a warning about both 'inline' and 'noinline'.
'inline';

function f() {
  'noinline';
  return 1;
}

// CHECK-NOT: {{.*}}warning{{.*}}
// CHECK: 1
print(f());
