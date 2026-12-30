/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -Xcompile=false -dump-sema %s | %FileCheck %s --match-full-lines
// RUN: %hermesc -dump-sema %s | %FileCheck %s --match-full-lines

// Identifiers behind a `with` are resolved like others, and marked. This is the
// same when resolving on behalf of a parser. The assignment to `c` used to be
// an error there, although it can be a property of the object.

function f(o) {
  const c = 1;
  with (o) {
    let z;
    c = z;
  }
}

// CHECK:            WithStatement Scope %s.3
// CHECK-NEXT:                Id 'o' [D:E:%d.{{[0-9]+}} 'o']
// CHECK:                            Id 'z' [D:E:%d.{{[0-9]+}} 'z']
// CHECK:                            Id 'c' [D:E:%d.{{[0-9]+}} 'c'] WITH
// CHECK-NEXT:                            Id 'z' [D:E:%d.{{[0-9]+}} 'z']
