/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// `this` and rest parameters in the signatures of an interface.
interface A {
  m(this: B, x: C, ...y: D[]): void;
  (...x: B[]): C;
  n(this
    : B): C;
}

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TSInterfaceDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "A"
// CHECK-NEXT:      },
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "TSInterfaceBody",
// CHECK-NEXT:        "body": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSMethodSignature",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "m"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "this",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeAnnotation",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "B"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeParameters": null
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              },
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "x",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeAnnotation",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "C"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeParameters": null
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              },
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "RestElement",
// CHECK-NEXT:                "argument": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "y",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeAnnotation",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSArrayType",
// CHECK-NEXT:                      "elementType": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "D"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSVoidKeyword"
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "kind": "method",
// CHECK-NEXT:            "optional": false,
// CHECK-NEXT:            "computed": false
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSCallSignatureDeclaration",
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "RestElement",
// CHECK-NEXT:                "argument": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "x",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeAnnotation",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSArrayType",
// CHECK-NEXT:                      "elementType": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "B"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "C"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TSMethodSignature",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "n"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "this",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeAnnotation",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "B"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeParameters": null
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "C"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "kind": "method",
// CHECK-NEXT:            "optional": false,
// CHECK-NEXT:            "computed": false
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "extends": [],
// CHECK-NEXT:      "typeParameters": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
