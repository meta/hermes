/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// `{`, `[` and `readonly` after a '(' can start a type or a parameter.
let a: ({x: number} | null);
let b: ([A, B][]);
let c: ({});
let d: ([A]);
let e: (readonly A[]);
let f: (readonly [A]);
let f1 = (p): (readonly
  [A]) => p;
let g: ({x: A}) => B;
let h: ([A], y) => B;
let i: ({x}: A) => B;
let j: (readonly A) => B;
let k: (readonly [A]) => B;
let l: (readonly: A, static, public?: B) => C;
let m = (p): ({x: A} | null) => p;
let n = (p): ({x: A, [k: string]: B}) => p;
let o = (p): ([a: A, b?: B, ...c: C[]]) => p;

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
// CHECK-NEXT:                "type": "TSUnionType",
// CHECK-NEXT:                "types": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeLiteral",
// CHECK-NEXT:                    "members": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "TSPropertySignature",
// CHECK-NEXT:                        "key": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "x"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeAnnotation": {
// CHECK-NEXT:                          "type": "TSTypeAnnotation",
// CHECK-NEXT:                          "typeAnnotation": {
// CHECK-NEXT:                            "type": "TSNumberKeyword"
// CHECK-NEXT:                          }
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "initializer": null,
// CHECK-NEXT:                        "optional": false,
// CHECK-NEXT:                        "computed": false,
// CHECK-NEXT:                        "readonly": false,
// CHECK-NEXT:                        "static": false,
// CHECK-NEXT:                        "export": false
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ]
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSLiteralType",
// CHECK-NEXT:                    "literal": {
// CHECK-NEXT:                      "type": "NullLiteral"
// CHECK-NEXT:                    }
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
// CHECK-NEXT:                "type": "TSArrayType",
// CHECK-NEXT:                "elementType": {
// CHECK-NEXT:                  "type": "TSTupleType",
// CHECK-NEXT:                  "elementTypes": [
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "A"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "B"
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
// CHECK-NEXT:            "name": "c",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeLiteral",
// CHECK-NEXT:                "members": []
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
// CHECK-NEXT:                "type": "TSTupleType",
// CHECK-NEXT:                "elementTypes": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeReference",
// CHECK-NEXT:                    "typeName": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "A"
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
// CHECK-NEXT:            "name": "e",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "readonly",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSArrayType",
// CHECK-NEXT:                  "elementType": {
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
// CHECK-NEXT:          "init": null,
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "f",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "readonly",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTupleType",
// CHECK-NEXT:                  "elementTypes": [
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "A"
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
// CHECK-NEXT:          "init": {
// CHECK-NEXT:            "type": "ArrowFunctionExpression",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "p"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "body": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "p"
// CHECK-NEXT:            },
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeOperator",
// CHECK-NEXT:                "operator": "readonly",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTupleType",
// CHECK-NEXT:                  "elementTypes": [
// CHECK-NEXT:                    {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "A"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    }
// CHECK-NEXT:                  ]
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "expression": true,
// CHECK-NEXT:            "async": false
// CHECK-NEXT:          },
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "f1"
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
// CHECK-NEXT:            "name": "g",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "ObjectPattern",
// CHECK-NEXT:                    "properties": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "Property",
// CHECK-NEXT:                        "key": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "x"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "value": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "A"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "kind": "init",
// CHECK-NEXT:                        "computed": false,
// CHECK-NEXT:                        "method": false,
// CHECK-NEXT:                        "shorthand": false
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ]
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "B"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:            "name": "h",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "ArrayPattern",
// CHECK-NEXT:                    "elements": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "A"
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ]
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "y"
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "B"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:            "name": "i",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "ObjectPattern",
// CHECK-NEXT:                    "properties": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "Property",
// CHECK-NEXT:                        "key": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "x"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "value": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "x"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "kind": "init",
// CHECK-NEXT:                        "computed": false,
// CHECK-NEXT:                        "method": false,
// CHECK-NEXT:                        "shorthand": true
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ],
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "A"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "B"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:            "name": "j",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSParameterProperty",
// CHECK-NEXT:                    "parameter": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "A"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "accessibility": null,
// CHECK-NEXT:                    "readonly": true,
// CHECK-NEXT:                    "static": false,
// CHECK-NEXT:                    "export": false,
// CHECK-NEXT:                    "override": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "B"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:            "name": "k",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSParameterProperty",
// CHECK-NEXT:                    "parameter": {
// CHECK-NEXT:                      "type": "ArrayPattern",
// CHECK-NEXT:                      "elements": [
// CHECK-NEXT:                        {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "A"
// CHECK-NEXT:                        }
// CHECK-NEXT:                      ]
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "accessibility": null,
// CHECK-NEXT:                    "readonly": true,
// CHECK-NEXT:                    "static": false,
// CHECK-NEXT:                    "export": false,
// CHECK-NEXT:                    "override": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "B"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:            "name": "l",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSFunctionType",
// CHECK-NEXT:                "params": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "readonly",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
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
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "static"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "public",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "B"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "optional": true
// CHECK-NEXT:                  }
// CHECK-NEXT:                ],
// CHECK-NEXT:                "returnType": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "C"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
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
// CHECK-NEXT:                "name": "p"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "body": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "p"
// CHECK-NEXT:            },
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSUnionType",
// CHECK-NEXT:                "types": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSTypeLiteral",
// CHECK-NEXT:                    "members": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "TSPropertySignature",
// CHECK-NEXT:                        "key": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "x"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeAnnotation": {
// CHECK-NEXT:                          "type": "TSTypeAnnotation",
// CHECK-NEXT:                          "typeAnnotation": {
// CHECK-NEXT:                            "type": "TSTypeReference",
// CHECK-NEXT:                            "typeName": {
// CHECK-NEXT:                              "type": "Identifier",
// CHECK-NEXT:                              "name": "A"
// CHECK-NEXT:                            },
// CHECK-NEXT:                            "typeParameters": null
// CHECK-NEXT:                          }
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "initializer": null,
// CHECK-NEXT:                        "optional": false,
// CHECK-NEXT:                        "computed": false,
// CHECK-NEXT:                        "readonly": false,
// CHECK-NEXT:                        "static": false,
// CHECK-NEXT:                        "export": false
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ]
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSLiteralType",
// CHECK-NEXT:                    "literal": {
// CHECK-NEXT:                      "type": "NullLiteral"
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "expression": true,
// CHECK-NEXT:            "async": false
// CHECK-NEXT:          },
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "m"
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
// CHECK-NEXT:                "name": "p"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "body": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "p"
// CHECK-NEXT:            },
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeLiteral",
// CHECK-NEXT:                "members": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSPropertySignature",
// CHECK-NEXT:                    "key": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "x"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "A"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "initializer": null,
// CHECK-NEXT:                    "optional": false,
// CHECK-NEXT:                    "computed": false,
// CHECK-NEXT:                    "readonly": false,
// CHECK-NEXT:                    "static": false,
// CHECK-NEXT:                    "export": false
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSIndexSignature",
// CHECK-NEXT:                    "parameters": [
// CHECK-NEXT:                      {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "k",
// CHECK-NEXT:                        "typeAnnotation": {
// CHECK-NEXT:                          "type": "TSTypeAnnotation",
// CHECK-NEXT:                          "typeAnnotation": {
// CHECK-NEXT:                            "type": "TSStringKeyword"
// CHECK-NEXT:                          }
// CHECK-NEXT:                        }
// CHECK-NEXT:                      }
// CHECK-NEXT:                    ],
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSTypeAnnotation",
// CHECK-NEXT:                      "typeAnnotation": {
// CHECK-NEXT:                        "type": "TSTypeReference",
// CHECK-NEXT:                        "typeName": {
// CHECK-NEXT:                          "type": "Identifier",
// CHECK-NEXT:                          "name": "B"
// CHECK-NEXT:                        },
// CHECK-NEXT:                        "typeParameters": null
// CHECK-NEXT:                      }
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "readonly": false,
// CHECK-NEXT:                    "static": false
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "expression": true,
// CHECK-NEXT:            "async": false
// CHECK-NEXT:          },
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "n"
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
// CHECK-NEXT:                "name": "p"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "body": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "p"
// CHECK-NEXT:            },
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTupleType",
// CHECK-NEXT:                "elementTypes": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSNamedTupleMember",
// CHECK-NEXT:                    "label": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "a"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "elementType": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "A"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "optional": false
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSNamedTupleMember",
// CHECK-NEXT:                    "label": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "b"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "elementType": {
// CHECK-NEXT:                      "type": "TSTypeReference",
// CHECK-NEXT:                      "typeName": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "B"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "typeParameters": null
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "optional": true
// CHECK-NEXT:                  },
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "TSRestType",
// CHECK-NEXT:                    "typeAnnotation": {
// CHECK-NEXT:                      "type": "TSNamedTupleMember",
// CHECK-NEXT:                      "label": {
// CHECK-NEXT:                        "type": "Identifier",
// CHECK-NEXT:                        "name": "c"
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "elementType": {
// CHECK-NEXT:                        "type": "TSArrayType",
// CHECK-NEXT:                        "elementType": {
// CHECK-NEXT:                          "type": "TSTypeReference",
// CHECK-NEXT:                          "typeName": {
// CHECK-NEXT:                            "type": "Identifier",
// CHECK-NEXT:                            "name": "C"
// CHECK-NEXT:                          },
// CHECK-NEXT:                          "typeParameters": null
// CHECK-NEXT:                        }
// CHECK-NEXT:                      },
// CHECK-NEXT:                      "optional": false
// CHECK-NEXT:                    }
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "expression": true,
// CHECK-NEXT:            "async": false
// CHECK-NEXT:          },
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "o"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ]
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
