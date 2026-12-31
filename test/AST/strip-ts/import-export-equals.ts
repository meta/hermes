/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -transform-ts -commonjs -dump-transformed-js %s 2>&1) | %FileCheck %s --match-full-lines

// These have an effect at runtime.

import a = require('m');
// CHECK: {{.*}}import-export-equals.ts:[[@LINE-1]]:1: error: TypeScript `import =` is not supported with --transform-ts
// CHECK-NEXT: import a = require('m');
// CHECK-NEXT: ^~~~~~~~~~~~~~~~~~~~~~~~
import b = a.b;
// CHECK-NEXT: {{.*}}import-export-equals.ts:[[@LINE-1]]:1: error: TypeScript `import =` is not supported with --transform-ts
// CHECK-NEXT: import b = a.b;
// CHECK-NEXT: ^~~~~~~~~~~~~~~
export = b;
// CHECK-NEXT: {{.*}}import-export-equals.ts:[[@LINE-1]]:1: error: TypeScript `export =` is not supported with --transform-ts
// CHECK-NEXT: export = b;
// CHECK-NEXT: ^~~~~~~~~~~
