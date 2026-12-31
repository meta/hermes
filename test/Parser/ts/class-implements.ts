/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

class A implements B {}
class C<T> extends D<T> implements E.F<T>, G {}
(class implements B {});
(class A implements B {});

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ClassDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "A"
// CHECK-NEXT:      },
// CHECK-NEXT:      "superClass": null,
// CHECK-NEXT:      "implements": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSClassImplements",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "B"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "ClassBody",
// CHECK-NEXT:        "body": []
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ClassDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "C"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": {
// CHECK-NEXT:        "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSTypeParameter",
// CHECK-NEXT:            "name": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "T"
// CHECK-NEXT:            },
// CHECK-NEXT:            "constraint": null,
// CHECK-NEXT:            "default": null,
// CHECK-NEXT:            "const": false,
// CHECK-NEXT:            "in": false,
// CHECK-NEXT:            "out": false
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "superClass": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "D"
// CHECK-NEXT:      },
// CHECK-NEXT:      "superTypeArguments": {
// CHECK-NEXT:        "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "T"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "implements": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSClassImplements",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "TSQualifiedName",
// CHECK-NEXT:              "left": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "E"
// CHECK-NEXT:              },
// CHECK-NEXT:              "right": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "F"
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            ]
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "TSClassImplements",
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "G"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "ClassBody",
// CHECK-NEXT:        "body": []
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ClassExpression",
// CHECK-NEXT:        "id": null,
// CHECK-NEXT:        "superClass": null,
// CHECK-NEXT:        "implements": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSClassImplements",
// CHECK-NEXT:            "expression": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "B"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "ClassBody",
// CHECK-NEXT:          "body": []
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ClassExpression",
// CHECK-NEXT:        "id": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "A"
// CHECK-NEXT:        },
// CHECK-NEXT:        "superClass": null,
// CHECK-NEXT:        "implements": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSClassImplements",
// CHECK-NEXT:            "expression": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "B"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "ClassBody",
// CHECK-NEXT:          "body": []
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
