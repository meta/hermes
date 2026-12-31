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

type A = `a`;
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "typeParameters": null,
// CHECK-NEXT:       "typeAnnotation": {
// CHECK-NEXT:         "type": "TSLiteralType",
// CHECK-NEXT:         "literal": {
// CHECK-NEXT:           "type": "TemplateLiteral",
// CHECK-NEXT:           "quasis": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "TemplateElement",
// CHECK-NEXT:               "tail": true,
// CHECK-NEXT:               "cooked": "a",
// CHECK-NEXT:               "raw": "a"
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "expressions": []
// CHECK-NEXT:         }
// CHECK-NEXT:       }
// CHECK-NEXT:     },

type A = `a${B | C}b${D}`;
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "typeParameters": null,
// CHECK-NEXT:       "typeAnnotation": {
// CHECK-NEXT:         "type": "TSTemplateLiteralType",
// CHECK-NEXT:         "quasis": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TemplateElement",
// CHECK-NEXT:             "tail": false,
// CHECK-NEXT:             "cooked": "a",
// CHECK-NEXT:             "raw": "a"
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TemplateElement",
// CHECK-NEXT:             "tail": false,
// CHECK-NEXT:             "cooked": "b",
// CHECK-NEXT:             "raw": "b"
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TemplateElement",
// CHECK-NEXT:             "tail": true,
// CHECK-NEXT:             "cooked": "",
// CHECK-NEXT:             "raw": ""
// CHECK-NEXT:           }
// CHECK-NEXT:         ],
// CHECK-NEXT:         "types": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSUnionType",
// CHECK-NEXT:             "types": [
// CHECK-NEXT:               {
// CHECK-NEXT:                 "type": "TSTypeReference",
// CHECK-NEXT:                 "typeName": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "B"
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "typeParameters": null
// CHECK-NEXT:               },
// CHECK-NEXT:               {
// CHECK-NEXT:                 "type": "TSTypeReference",
// CHECK-NEXT:                 "typeName": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "C"
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "typeParameters": null
// CHECK-NEXT:               }
// CHECK-NEXT:             ]
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSTypeReference",
// CHECK-NEXT:             "typeName": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "D"
// CHECK-NEXT:             },
// CHECK-NEXT:             "typeParameters": null
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
