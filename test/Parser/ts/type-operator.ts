/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// `keyof`, `readonly` and `unique` bind weaker than `[]`, and stronger than `&`.
let a: keyof A[] & B;
let b: readonly string[][];
let c: unique symbol;
let d: keyof readonly A.B<C>[keyof D][];
let e: (keyof A)[];
// The operand is not a function type, so the `=>` is that of the arrow function.
let f = (x): keyof (A) => x;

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
// CHECK-NEXT:            "name": "a",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSIntersectionType",
// CHECK-NEXT:                "types": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeOperator",
// CHECK-NEXT:                    "operator": "keyof",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSArrayType",
// CHECK-NEXT:                      "elementType": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "A"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "B"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeParameters": null
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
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
// CHECK-NEXT:            "name": "b",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "readonly",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSArrayType",
// CHECK-NEXT:                  "elementType": {
// CHECK-NEXT:                    "type": "TSArrayType",
// CHECK-NEXT:                    "elementType": {
// CHECK-NEXT:                      "type": "TSStringKeyword"
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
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
// CHECK-NEXT:            "name": "c",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "unique",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSSymbolKeyword"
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
// CHECK-NEXT:            "name": "d",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "keyof",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeOperator",
// CHECK-NEXT:                  "operator": "readonly",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSArrayType",
// CHECK-NEXT:                    "elementType": {
// CHECK-NEXT:                      "type": "TSIndexedAccessType",
// CHECK-NEXT:                      "objectType": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "TSQualifiedName",
// CHECK-NEXT:                          "left": {
// CHECK-NEXT:                            "type": "Identifier",
// CHECK-NEXT:                            "name": "A"
// CHECK-NEXT:                          },
// CHECK-NEXT:                          "right": {
// CHECK-NEXT:                            "type": "Identifier",
// CHECK-NEXT:                            "name": "B"
// CHECK-NEXT:                          }
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": {
// CHECK-NEXT:                          "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:                          "params": [
// CHECK-NEXT:                            {
// CHECK-NEXT:                              "type": "TSTypeReference",
// CHECK-NEXT:                              "typeName": {
// CHECK-NEXT:                                "type": "Identifier",
// CHECK-NEXT:                                "name": "C"
// CHECK-NEXT:                              },
// CHECK-NEXT:                              "typeParameters": null
// CHECK-NEXT:                            }
// CHECK-NEXT:                          ]
// CHECK-NEXT:                        }
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "indexType": {
// CHECK-NEXT:                        "type": "TSTypeOperator",
// CHECK-NEXT:                        "operator": "keyof",
// CHECK-NEXT:                        "typeAnnotation": {
// CHECK-NEXT:                          "type": "TSTypeReference",
// CHECK-NEXT:                          "typeName": {
// CHECK-NEXT:                            "type": "Identifier",
// CHECK-NEXT:                            "name": "D"
// CHECK-NEXT:                          },
// CHECK-NEXT:                          "typeParameters": null
// CHECK-NEXT:                        }
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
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
// CHECK-NEXT:            "name": "e",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSArrayType",
// CHECK-NEXT:                "elementType": {
// CHECK-NEXT:                  "type": "TSTypeOperator",
// CHECK-NEXT:                  "operator": "keyof",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "A"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeParameters": null
// CHECK-NEXT:                  }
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
// CHECK-NEXT:          "init": {
// CHECK-NEXT:            "type": "ArrowFunctionExpression",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "x"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "body": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "x"
// CHECK-NEXT:            },
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "keyof",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "A"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "expression": true,
// CHECK-NEXT:            "async": false
// CHECK-NEXT:          },
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "f"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ]
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
