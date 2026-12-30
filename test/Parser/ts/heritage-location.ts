/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -dump-source-location=range -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

class A implements B.C<D>, E {}
interface F extends B.C<D>, E {}

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ClassDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "A",
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          322,
// CHECK-NEXT:          323
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "superClass": null,
// CHECK-NEXT:      "implements": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSClassImplements",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "TSQualifiedName",
// CHECK-NEXT:              "left": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "B",
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  335,
// CHECK-NEXT:                  336
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "right": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "C",
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  337,
// CHECK-NEXT:                  338
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                335,
// CHECK-NEXT:                338
// CHECK-NEXT:              ]
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              335,
// CHECK-NEXT:              338
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "D",
// CHECK-NEXT:                  "range": [
// CHECK-NEXT:                    339,
// CHECK-NEXT:                    340
// CHECK-NEXT:                  ]
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null,
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  339,
// CHECK-NEXT:                  340
// CHECK-NEXT:                ]
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              338,
// CHECK-NEXT:              341
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            335,
// CHECK-NEXT:            341
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSClassImplements",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "E",
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                343,
// CHECK-NEXT:                344
// CHECK-NEXT:              ]
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              343,
// CHECK-NEXT:              344
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            343,
// CHECK-NEXT:            344
// CHECK-NEXT:          ]
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "ClassBody",
// CHECK-NEXT:        "body": [],
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          345,
// CHECK-NEXT:          347
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "range": [
// CHECK-NEXT:        316,
// CHECK-NEXT:        347
// CHECK-NEXT:      ]
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TSInterfaceDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "F",
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          358,
// CHECK-NEXT:          359
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "TSInterfaceBody",
// CHECK-NEXT:        "body": [],
// CHECK-NEXT:        "range": [
// CHECK-NEXT:          378,
// CHECK-NEXT:          380
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "extends": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSInterfaceHeritage",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "TSQualifiedName",
// CHECK-NEXT:              "left": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "B",
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  368,
// CHECK-NEXT:                  369
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "right": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "C",
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  370,
// CHECK-NEXT:                  371
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                368,
// CHECK-NEXT:                371
// CHECK-NEXT:              ]
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              368,
// CHECK-NEXT:              371
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "D",
// CHECK-NEXT:                  "range": [
// CHECK-NEXT:                    372,
// CHECK-NEXT:                    373
// CHECK-NEXT:                  ]
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null,
// CHECK-NEXT:                "range": [
// CHECK-NEXT:                  372,
// CHECK-NEXT:                  373
// CHECK-NEXT:                ]
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              371,
// CHECK-NEXT:              374
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            368,
// CHECK-NEXT:            374
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSInterfaceHeritage",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "E",
// CHECK-NEXT:              "range": [
// CHECK-NEXT:                376,
// CHECK-NEXT:                377
// CHECK-NEXT:              ]
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "range": [
// CHECK-NEXT:              376,
// CHECK-NEXT:              377
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null,
// CHECK-NEXT:          "range": [
// CHECK-NEXT:            376,
// CHECK-NEXT:            377
// CHECK-NEXT:          ]
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "range": [
// CHECK-NEXT:        348,
// CHECK-NEXT:        380
// CHECK-NEXT:      ]
// CHECK-NEXT:    }
// CHECK-NEXT:  ],
// CHECK-NEXT:  "range": [
// CHECK-NEXT:    316,
// CHECK-NEXT:    380
// CHECK-NEXT:  ]
// CHECK-NEXT:}
