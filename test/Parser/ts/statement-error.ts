/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'import b = a.default;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ALIAS
// RUN: (! printf 'const x: T;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=CONST
// RUN: (! printf 'declare declare let x' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECLARE
// RUN: (! printf 'export import x from "m"' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=IMPORT
// RUN: (! printf 'import x = require(m)' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=REQUIRE
// RUN: (! printf 'export as x' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=EXPORT
// RUN: (! printf 'for (let x!: T;;) ;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=FOR
// RUN: (! printf 'let x: T!: U' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TWICE
// RUN: (! printf 'import defer {a} from "m"' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DEFER
// RUN: (! printf 'new import.defer' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NEWDEFER
// RUN: (! printf 'import x, {} = a' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=NAMES
// RUN: (! printf 'import x: T = a' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=TYPE
// RUN: (! printf 'declare @d class A {}' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DECORATOR

// CONST: :1:7: error: missing initializer in const declaration
// DECLARE: :1:9: error: ';' expected
// IMPORT: :1:8: error: an import declaration can't be exported
// REQUIRE: :1:20: error: 'string' expected in 'require' of import declaration
// EXPORT: :1:11: error: 'namespace' expected after 'export as'
// TWICE: :1:9: error: ';' expected
// DEFER: :1:14: error: 'from' expected
// NEWDEFER: :1:5: error: cannot use 'new' with 'import()'
// NAMES: :1:14: error: 'from' expected
// TYPE: :1:9: error: 'from' expected
// DECORATOR: :1:9: error: ';' expected
// FOR: :1:11: error: ';' or 'in' expected inside 'for'

// Words like `default`, which are always reserved, are allowed after the '.' in
// types, but not here.
// ALIAS: :1:14: error: 'identifier' expected in qualified type name
