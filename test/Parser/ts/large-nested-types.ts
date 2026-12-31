/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! echo "let a:" "()=>/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "new()=>/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "(this:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "<T extends /*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "A extends B?/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "A extends B?C:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "({}:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "({a=<T>(x:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "a =" "<T extends {[/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "a =" "async <T extends {[/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "({a:{a:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast -ferror-limit=1 - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a: readonly A; let b:" "({a:{a:/*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast -ferror-limit=1 - 2>&1 ) | %FileCheck -match-full-lines --check-prefix=OTHER %s
// RUN: (! echo "async():" "keyof /*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "infer U extends /*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s
// RUN: (! echo "let a:" "keyof /*"{1..5000}"*/" | %hermesc -parse-ts -dump-ast - 2>&1 ) | %FileCheck -match-full-lines %s

// CHECK:<stdin>:{{.*}}: error: Too many nested expressions/statements/declarations
// OTHER:<stdin>:1:17: error: 'readonly' is only allowed for array and tuple types
// OTHER:Emitted 1 errors. exiting.
