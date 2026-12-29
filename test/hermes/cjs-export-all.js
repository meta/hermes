/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs %s %S/cjs-export-all-reexport.js %S/cjs-export-all-lazy.js | %FileCheck --match-full-lines %s

// `export *` reads the properties directly from the hidden class of the
// exports, which can be a lazy object.

print(Object.keys(require('./cjs-export-all-reexport.js')).length);
// CHECK: 16
