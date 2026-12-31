/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

class A {
  method<T>(x: T): T {}
  static bounds<T extends object, U = T>(x: T): U {}
  #private<T>() {}
}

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
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "ClassBody",
// CHECK-NEXT:        "body": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "MethodDefinition",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "method"
// CHECK-NEXT:            },
// CHECK-NEXT:            "value": {
// CHECK-NEXT:              "type": "FunctionExpression",
// CHECK-NEXT:              "id": null,
// CHECK-NEXT:              "params": [
// CHECK-NEXT:                {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "x",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeAnnotation",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "T"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              ],
// CHECK-NEXT:              "body": {
// CHECK-NEXT:                "type": "BlockStatement",
// CHECK-NEXT:                "body": []
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": {
// CHECK-NEXT:                "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeParameter",
// CHECK-NEXT:                    "name": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "T"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "constraint": null,
// CHECK-NEXT:                    "default": null,
// CHECK-NEXT:                    "const": false,
// CHECK-NEXT:                    "in": false,
// CHECK-NEXT:                    "out": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "returnType": {
// CHECK-NEXT:                "type": "TSTypeAnnotation",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "T"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              },
// CHECK-NEXT:              "generator": false,
// CHECK-NEXT:              "async": false
// CHECK-NEXT:            },
// CHECK-NEXT:            "kind": "method",
// CHECK-NEXT:            "computed": false,
// CHECK-NEXT:            "static": false
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "MethodDefinition",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "bounds"
// CHECK-NEXT:            },
// CHECK-NEXT:            "value": {
// CHECK-NEXT:              "type": "FunctionExpression",
// CHECK-NEXT:              "id": null,
// CHECK-NEXT:              "params": [
// CHECK-NEXT:                {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "x",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeAnnotation",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "T"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              ],
// CHECK-NEXT:              "body": {
// CHECK-NEXT:                "type": "BlockStatement",
// CHECK-NEXT:                "body": []
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": {
// CHECK-NEXT:                "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeParameter",
// CHECK-NEXT:                    "name": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "T"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "constraint": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "object"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "default": null,
// CHECK-NEXT:                    "const": false,
// CHECK-NEXT:                    "in": false,
// CHECK-NEXT:                    "out": false
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeParameter",
// CHECK-NEXT:                    "name": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "U"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "constraint": null,
// CHECK-NEXT:                    "default": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "T"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "const": false,
// CHECK-NEXT:                    "in": false,
// CHECK-NEXT:                    "out": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "returnType": {
// CHECK-NEXT:                "type": "TSTypeAnnotation",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "U"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              },
// CHECK-NEXT:              "generator": false,
// CHECK-NEXT:              "async": false
// CHECK-NEXT:            },
// CHECK-NEXT:            "kind": "method",
// CHECK-NEXT:            "computed": false,
// CHECK-NEXT:            "static": true
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "MethodDefinition",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "PrivateName",
// CHECK-NEXT:              "id": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "private"
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "value": {
// CHECK-NEXT:              "type": "FunctionExpression",
// CHECK-NEXT:              "id": null,
// CHECK-NEXT:              "params": [],
// CHECK-NEXT:              "body": {
// CHECK-NEXT:                "type": "BlockStatement",
// CHECK-NEXT:                "body": []
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": {
// CHECK-NEXT:                "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeParameter",
// CHECK-NEXT:                    "name": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "T"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "constraint": null,
// CHECK-NEXT:                    "default": null,
// CHECK-NEXT:                    "const": false,
// CHECK-NEXT:                    "in": false,
// CHECK-NEXT:                    "out": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              "generator": false,
// CHECK-NEXT:              "async": false
// CHECK-NEXT:            },
// CHECK-NEXT:            "kind": "method",
// CHECK-NEXT:            "computed": false,
// CHECK-NEXT:            "static": false
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      }
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
