/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: (! printf 'type A =\n010;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TYPE
// RUN: (! printf 'type A = {\n09: B};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TYPE
// RUN: (! printf 'type A =\n09.5;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECIMAL
// RUN: (! printf 'type A = {get 010(): B};' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=GET
// RUN: (! printf 'type A =\n| -010;' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck %s --check-prefix=SAMELINE
// RUN: (! printf 'type A =\n-\n010;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=MINUS
// RUN: printf 'interface I {} 010; interface J {} /a/.test(x);' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=TS

// TYPE: :2:1: error: Octal literals must use '0o' in strict mode
// DECIMAL: :2:1: error: Decimals with leading zeros are not allowed in strict mode
// GET: :1:15: error: Octal literals must use '0o' in strict mode
// TS: "type":"NumericLiteral","value":8{{.*}}"type":"RegExpLiteral"
// SAMELINE: :2:4: error: Octal literals must use '0o' in strict mode
// MINUS: :3:1: error: Octal literals must use '0o' in strict mode

// The token on the line after a type or a declaration is not a part of a type.
type A = B
010;
x as T
011;
declare var x: T
/a/.test(x);
interface I {}
/b/.test(x);
declare interface J {}
09.5;
declare module M {}
/c/.test(x);
declare namespace N {}
/d/.test(x);

// CHECK: "type":"TypeAlias"
// CHECK-SAME: "type":"NumericLiteral","value":8
// CHECK-SAME: "type":"NumericLiteral","value":9,
// CHECK-SAME: "type":"RegExpLiteral","pattern":"a"
// CHECK-SAME: "type":"InterfaceDeclaration"
// CHECK-SAME: "type":"RegExpLiteral","pattern":"b"
// CHECK-SAME: "type":"DeclareInterface"
// CHECK-SAME: "type":"NumericLiteral","value":9.5
// CHECK-SAME: "type":"DeclareModule"
// CHECK-SAME: "type":"RegExpLiteral","pattern":"c"
// CHECK-SAME: "type":"DeclareNamespace"
// CHECK-SAME: "type":"RegExpLiteral","pattern":"d"
