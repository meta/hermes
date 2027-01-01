/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf 'function f(this: T, a: T, b?: T = 1): T {} class A<T> { declare c: T; +d: T = e; }' | %hermesc -parse-flow -dump-js -pretty=0 - | %FileCheck %s --match-full-lines
// RUN: (! printf '1;\ntype A = B;' | %hermesc -parse-flow -dump-js - 2>&1) | %FileCheck %s --match-full-lines --check-prefix=ALIAS
// RUN: (! printf 'import type {A} from "a";' | %hermesc -parse-ts -dump-js - 2>&1) | %FileCheck %s --match-full-lines --check-prefix=IMPORT
// RUN: (! printf 'class A { accessor a = 1 }' | %hermesc -parse-ts -dump-js - 2>&1) | %FileCheck %s --match-full-lines --check-prefix=ACCESSOR
// RUN: (! printf 'class A { a(): B; a() {} }' | %hermesc -parse-ts -dump-js - 2>&1) | %FileCheck %s --match-full-lines --check-prefix=OVERLOAD
// RUN: (! printf 'a = <b/>;' | %hermesc -parse-jsx -dump-js - 2>&1) | %FileCheck %s --match-full-lines --check-prefix=JSX
// RUN: printf 'class A { private a: B = 1; constructor(b: B) {} c?(): D; }' | %hermesc -transform-ts -dump-transformed-js -pretty=0 - | %FileCheck %s --match-full-lines --check-prefix=STRIP

// Type annotations are left out.
// CHECK: function f(a,b=1){}class A{d = e;}

// Everything else is an error, and nothing is printed.
// ALIAS: <stdin>:2:1: error: can't print this as JavaScript: TypeAlias
// ALIAS-NEXT: type A = B;
// ALIAS-NEXT: ^~~~~~~~~~~
// ALIAS-NEXT: Emitted 1 errors. exiting.
// IMPORT: <stdin>:1:1: error: can't print this as JavaScript: ImportDeclaration
// ACCESSOR: <stdin>:1:11: error: can't print this as JavaScript: TSModifiers
// OVERLOAD: <stdin>:1:{{[0-9]+}}: error: can't print this as JavaScript: {{.*}}
// JSX: <stdin>:1:5: error: can't print this as JavaScript: JSXElement
// STRIP: class A{a = 1;constructor(b){}}
