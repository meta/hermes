/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// Types in parentheses that start like the parameter of a function type.
let union: (a | b)[];
let constructorType: (new () => a);
let functionType: (a: b, c) => d;

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "VariableDeclaration",
// CHECK-NEXT:      "kind": "let",
// CHECK-NEXT:      "declarations": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "VariableDeclarator",
// CHECK-NEXT:          "init": null,
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "union",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSArrayType",
// CHECK-NEXT:                "elementType": {
// CHECK-NEXT:                  "type": "TSUnionType",
// CHECK-NEXT:                  "types": [
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "a"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "b"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    }
// CHECK-NEXT:                  ]
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ]
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "VariableDeclaration",
// CHECK-NEXT:      "kind": "let",
// CHECK-NEXT:      "declarations": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "VariableDeclarator",
// CHECK-NEXT:          "init": null,
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "constructorType",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSConstructorType",
// CHECK-NEXT:                "params": [],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "a"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null,
// CHECK-NEXT:                "abstract": false
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ]
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "VariableDeclaration",
// CHECK-NEXT:      "kind": "let",
// CHECK-NEXT:      "declarations": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "VariableDeclarator",
// CHECK-NEXT:          "init": null,
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "functionType",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "a",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "b"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "c"
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "d"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ]
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
