/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -dump-ast -pretty=0 %s | %FileCheck %s
// RUN: %hermesc -dump-js %s | %FileCheck %s --check-prefix=JS --match-full-lines
// RUN: (! %hermesc -commonjs -dump-ir %s 2>&1) | %FileCheck %s --check-prefix=COMPILE
// RUN: (! echo 'export * from "a" with {b: "c", "b": "d"};' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DUPLICATE
// RUN: (! echo 'export default a with {};' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=DEFAULT

export * from "a" with {type: "json"};
// CHECK: {"type":"ExportAllDeclaration","source":{"type":"StringLiteral","value":"a"},"attributes":[{"type":"ImportAttribute","key":{"type":"Identifier","name":"type"},"value":{"type":"StringLiteral","value":"json"}}],"exportKind":"value"}
// JS: export * from "a" with {type: "json"};
// COMPILE: :[[@LINE-3]]:1: error: import attributes are not supported

export * as b from "c" with {if: "d"};
// CHECK-SAME: {"type":"ExportNamedDeclaration","declaration":null,"specifiers":[{"type":"ExportNamespaceSpecifier","exported":{"type":"Identifier","name":"b"}}],"source":{"type":"StringLiteral","value":"c"},"attributes":[{"type":"ImportAttribute","key":{"type":"Identifier","name":"if"},"value":{"type":"StringLiteral","value":"d"}}],"exportKind":"value"}
// JS-NEXT: export * as b from "c" with {if: "d"};
// COMPILE: :[[@LINE-3]]:1: error: import attributes are not supported

export {e} from "f" with {"g": "h", i: "j",}
// CHECK-SAME: "source":{"type":"StringLiteral","value":"f"},"attributes":[{"type":"ImportAttribute","key":{"type":"StringLiteral","value":"g"},"value":{"type":"StringLiteral","value":"h"}},{"type":"ImportAttribute","key":{"type":"Identifier","name":"i"},"value":{"type":"StringLiteral","value":"j"}}],"exportKind":"value"}
// JS-NEXT: export {e} from "f" with {"g": "h", i: "j"};
// COMPILE: :[[@LINE-3]]:1: error: import attributes are not supported

// An empty list isn't printed.
export {k} from "l" with {};
// CHECK-SAME: "source":{"type":"StringLiteral","value":"l"},"exportKind":"value"}
// JS-NEXT: export {k} from "l";

// The clause can be on the next line.
export * from "m"
with {n: "o"}
p();
// CHECK-SAME: {"type":"ExportAllDeclaration","source":{"type":"StringLiteral","value":"m"},"attributes":[{"type":"ImportAttribute","key":{"type":"Identifier","name":"n"},"value":{"type":"StringLiteral","value":"o"}}],"exportKind":"value"},{"type":"ExpressionStatement"
// JS-NEXT: export * from "m" with {n: "o"};

// DUPLICATE: :1:33: error: duplicate key in import attributes
// DEFAULT: :1:18: error: ';' expected
