/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: printf '"use strict"; declare enum E { a = static }' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=ENUM
// RUN: printf 'declare class A extends let { m(package); [interface: T]: U }' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=CLASS
// RUN: printf 'declare class A extends mixin({static}) {}' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=SHORTHAND
// RUN: printf '"use strict"; let x: interface;' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=INTERFACE
// RUN: printf 'declare class A extends f(<static, T>(a: T) => 1) {}' | %hermesc -parse-ts -parse-jsx -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=TYPEPARAM
// RUN: printf 'declare class implements {}' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=IMPLEMENTS
// RUN: printf 'declare module "m" { export default class implements I {} }' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=NONAME

// ENUM: {"type":"TSEnumMember","id":{"type":"Identifier","name":"a"},"initializer":{"type":"Identifier","name":"static"}
// CLASS: "superClass":{"type":"Identifier","name":"let"}
// CLASS-SAME: "params":[{"type":"Identifier","name":"package"}]
// CLASS-SAME: {"type":"TSIndexSignature","parameters":[{"type":"Identifier","name":"interface"
// SHORTHAND: {"type":"Property","key":{"type":"Identifier","name":"static"},"value":{"type":"Identifier","name":"static"}
// This is a name in all types.
// INTERFACE: {"type":"TSTypeReference","typeName":{"type":"Identifier","name":"interface"}
// TYPEPARAM: {"type":"TSTypeParameter","name":{"type":"Identifier","name":"static"}
// IMPLEMENTS: "id":{"type":"Identifier","name":"implements"}
// NONAME: {"type":"ClassDeclaration","id":null
// NONAME-SAME: {"type":"TSClassImplements"

// The words are still reserved elsewhere, also right after a `declare`.
// RUN: (! printf '"use strict"; declare var a; static' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=AFTER
// RUN: (! printf '"use strict"; enum E { a = let }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=LET
// RUN: (! printf 'function* g() { declare class A extends yield {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=YIELD
// RUN: (! printf 'class A { declare a; [static]; }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=MEMBER
// RUN: (! printf 'class A { m(package) {} }' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=PARAM

// AFTER: :1:30: error: invalid expression
// LET: :1:28: error: Unexpected usage of 'let' as an identifier reference
// YIELD: :1:41: error: Unexpected usage of 'yield' as an identifier reference
// MEMBER: :1:23: error: invalid expression
// PARAM: :1:13: error: identifier, '{' or '[' expected in binding pattern
