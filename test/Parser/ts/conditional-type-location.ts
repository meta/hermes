/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -dump-source-location=range -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// The union ends before `extends`.
type A = (B) | keyof infer U extends C ? D : E;
// The conditional type starts at the parenthesis.
type F = (G) extends H ? I : J;

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "A",
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          357,
// CHECK-NEXT:          358
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "typeAnnotation": {
// CHECK-NEXT:        "type": "TSConditionalType",
// CHECK-NEXT:        "checkType": {
// CHECK-NEXT:          "type": "TSUnionType",
// CHECK-NEXT:          "types": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "B",
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  362,
// CHECK-NEXT:                  363
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null,
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                362,
// CHECK-NEXT:                363
// CHECK-NEXT:              ]
// CHECK-NEXT:            },
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeOperator",
// CHECK-NEXT:              "operator": "keyof",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSInferType",
// CHECK-NEXT:                "typeParameter": {
// CHECK-NEXT:                  "type": "TSTypeParameter",
// CHECK-NEXT:                  "name": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "U",
// CHECK-NEXT:                    "range": [
// CHECK-NEXT:                      379,
// CHECK-NEXT:                      380
// CHECK-NEXT:                    ]
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "constraint": null,
// CHECK-NEXT:                  "default": null,
// CHECK-NEXT:                  "const": false,
// CHECK-NEXT:                  "in": false,
// CHECK-NEXT:                  "out": false,
// CHECK-NEXT:                  "range": [
// CHECK-NEXT:                    379,
// CHECK-NEXT:                    380
// CHECK-NEXT:                  ]
// CHECK-NEXT:                },
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  373,
// CHECK-NEXT:                  380
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                367,
// CHECK-NEXT:                380
// CHECK-NEXT:              ]
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            361,
// CHECK-NEXT:            380
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "extendsType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "C",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              389,
// CHECK-NEXT:              390
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            389,
// CHECK-NEXT:            390
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "trueType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "D",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              393,
// CHECK-NEXT:              394
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            393,
// CHECK-NEXT:            394
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "falseType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "E",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              397,
// CHECK-NEXT:              398
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            397,
// CHECK-NEXT:            398
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          361,
// CHECK-NEXT:          398
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "range": [
// CHECK-NEXT:        352,
// CHECK-NEXT:        399
// CHECK-NEXT:      ]
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "F",
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          456,
// CHECK-NEXT:          457
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "typeAnnotation": {
// CHECK-NEXT:        "type": "TSConditionalType",
// CHECK-NEXT:        "checkType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "G",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              461,
// CHECK-NEXT:              462
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            461,
// CHECK-NEXT:            462
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "extendsType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "H",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              472,
// CHECK-NEXT:              473
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            472,
// CHECK-NEXT:            473
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "trueType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "I",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              476,
// CHECK-NEXT:              477
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            476,
// CHECK-NEXT:            477
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "falseType": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "J",
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              480,
// CHECK-NEXT:              481
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            480,
// CHECK-NEXT:            481
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          460,
// CHECK-NEXT:          481
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "range": [
// CHECK-NEXT:        451,
// CHECK-NEXT:        482
// CHECK-NEXT:      ]
// CHECK-NEXT:    }
// CHECK-NEXT:  ],
// CHECK-NEXT:  "range": [
// CHECK-NEXT:    352,
// CHECK-NEXT:    482
// CHECK-NEXT:  ]
// CHECK-NEXT:}
