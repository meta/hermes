/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -parse-ts -dump-transpiled-ast -pretty -script %s | %FileCheckOrRegen %s --match-full-lines

(function (): number {});
((): string => {});

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "FunctionExpression",
// CHECK-NEXT:        "id": null,
// CHECK-NEXT:        "params": [],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "BlockStatement",
// CHECK-NEXT:          "body": []
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "NumberTypeAnnotation"
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "generator": false,
// CHECK-NEXT:        "async": false
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ArrowFunctionExpression",
// CHECK-NEXT:        "params": [],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "BlockStatement",
// CHECK-NEXT:          "body": []
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "StringTypeAnnotation"
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": false,
// CHECK-NEXT:        "async": false
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
