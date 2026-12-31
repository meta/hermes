/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -commonjs -dump-ir %s 2>&1) | %FileCheck %s --match-full-lines

import defer * as ns from "m";
// CHECK: {{.*}}:[[@LINE-1]]:1: error: `import defer` is not supported with --transform-ts
ns.x + import.defer("m");
// CHECK: {{.*}}:[[@LINE-1]]:8: error: `import defer` is not supported with --transform-ts
