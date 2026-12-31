/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheck %s --match-full-lines

// CHECK-LABEL: {
// CHECK-NEXT:   "type": "Program",
// CHECK-NEXT:   "body": [

class A {
  constructor(private x, public override readonly y?: T, readonly = 1) {}
}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ClassDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "superClass": null,
// CHECK-NEXT:       "body": {
// CHECK-NEXT:         "type": "ClassBody",
// CHECK-NEXT:         "body": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "MethodDefinition",
// CHECK-NEXT:             "key": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "constructor"
// CHECK-NEXT:             },
// CHECK-NEXT:             "value": {
// CHECK-NEXT:               "type": "FunctionExpression",
// CHECK-NEXT:               "id": null,
// CHECK-NEXT:               "params": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSParameterProperty",
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "x"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "accessibility": "private",
// CHECK-NEXT:                   "readonly": false,
// CHECK-NEXT:                   "static": false,
// CHECK-NEXT:                   "export": false,
// CHECK-NEXT:                   "override": false
// CHECK-NEXT:                 },
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSParameterProperty",
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "y",
// CHECK-NEXT:                     "typeAnnotation": {
// CHECK-NEXT:                       "type": "TSTypeAnnotation",
// CHECK-NEXT:                       "typeAnnotation": {
// CHECK-NEXT:                         "type": "TSTypeReference",
// CHECK-NEXT:                         "typeName": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "T"
// CHECK-NEXT:                         },
// CHECK-NEXT:                         "typeParameters": null
// CHECK-NEXT:                       }
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "optional": true
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "accessibility": "public",
// CHECK-NEXT:                   "readonly": true,
// CHECK-NEXT:                   "static": false,
// CHECK-NEXT:                   "export": false,
// CHECK-NEXT:                   "override": true
// CHECK-NEXT:                 },
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "AssignmentPattern",
// CHECK-NEXT:                   "left": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "readonly"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "right": {
// CHECK-NEXT:                     "type": "NumericLiteral",
// CHECK-NEXT:                     "value": 1,
// CHECK-NEXT:                     "raw": "1"
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               ],
// CHECK-NEXT:               "body": {
// CHECK-NEXT:                 "type": "BlockStatement",
// CHECK-NEXT:                 "body": []
// CHECK-NEXT:               },
// CHECK-NEXT:               "generator": false,
// CHECK-NEXT:               "async": false
// CHECK-NEXT:             },
// CHECK-NEXT:             "kind": "constructor",
// CHECK-NEXT:             "computed": false,
// CHECK-NEXT:             "static": false
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
