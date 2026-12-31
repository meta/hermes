/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

(<T>(x: T) => x);
(<T, U extends A = B>(x: T): U => x);
(async (x): Promise<A> => x);
(async <T>(x: T): Promise<T> => x);
// The `:` after the parentheses belongs to the arrow function, or to `?`.
c ? <T>(x): T => x : y;
c ? <T>(x) : y;
c ? <T>(x: T): T => (x) : y => y;
c ? <T>(): T => (x) : y => y;
c ? async (x): T => (x) : y => y;
// Not arrow functions.
(<T>(x));
(<T>(x).y);
async<T>(x);

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ArrowFunctionExpression",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "x"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": {
// CHECK-NEXT:          "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeParameter",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "constraint": null,
// CHECK-NEXT:              "default": null,
// CHECK-NEXT:              "const": false,
// CHECK-NEXT:              "in": false,
// CHECK-NEXT:              "out": false
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": true,
// CHECK-NEXT:        "async": false
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ArrowFunctionExpression",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "x"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": {
// CHECK-NEXT:          "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeParameter",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "constraint": null,
// CHECK-NEXT:              "default": null,
// CHECK-NEXT:              "const": false,
// CHECK-NEXT:              "in": false,
// CHECK-NEXT:              "out": false
// CHECK-NEXT:            },
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeParameter",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "U"
// CHECK-NEXT:              },
// CHECK-NEXT:              "constraint": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "A"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
// CHECK-NEXT:              "default": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "B"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
// CHECK-NEXT:              "const": false,
// CHECK-NEXT:              "in": false,
// CHECK-NEXT:              "out": false
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TSTypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "U"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": true,
// CHECK-NEXT:        "async": false
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ArrowFunctionExpression",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "x"
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TSTypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "Promise"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": {
// CHECK-NEXT:              "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:              "params": [
// CHECK-NEXT:                {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "A"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              ]
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": true,
// CHECK-NEXT:        "async": true
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ArrowFunctionExpression",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "body": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "x"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": {
// CHECK-NEXT:          "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeParameter",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "constraint": null,
// CHECK-NEXT:              "default": null,
// CHECK-NEXT:              "const": false,
// CHECK-NEXT:              "in": false,
// CHECK-NEXT:              "out": false
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TSTypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "Promise"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": {
// CHECK-NEXT:              "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:              "params": [
// CHECK-NEXT:                {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "T"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              ]
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": true,
// CHECK-NEXT:        "async": true
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ConditionalExpression",
// CHECK-NEXT:        "test": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "c"
// CHECK-NEXT:        },
// CHECK-NEXT:        "alternate": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "y"
// CHECK-NEXT:        },
// CHECK-NEXT:        "consequent": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "x"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeParameter",
// CHECK-NEXT:                "name": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "constraint": null,
// CHECK-NEXT:                "default": null,
// CHECK-NEXT:                "const": false,
// CHECK-NEXT:                "in": false,
// CHECK-NEXT:                "out": false
// CHECK-NEXT:              }
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "returnType": {
// CHECK-NEXT:            "type": "TSTypeAnnotation",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            }
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ConditionalExpression",
// CHECK-NEXT:        "test": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "c"
// CHECK-NEXT:        },
// CHECK-NEXT:        "alternate": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "y"
// CHECK-NEXT:        },
// CHECK-NEXT:        "consequent": {
// CHECK-NEXT:          "type": "TSTypeAssertion",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSTypeReference",
// CHECK-NEXT:            "typeName": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "T"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ConditionalExpression",
// CHECK-NEXT:        "test": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "c"
// CHECK-NEXT:        },
// CHECK-NEXT:        "alternate": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "y"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "y"
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "consequent": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "x",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "TSTypeAnnotation",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeReference",
// CHECK-NEXT:                  "typeName": {
// CHECK-NEXT:                    "type": "Identifier",
// CHECK-NEXT:                    "name": "T"
// CHECK-NEXT:                  },
// CHECK-NEXT:                  "typeParameters": null
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeParameter",
// CHECK-NEXT:                "name": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "constraint": null,
// CHECK-NEXT:                "default": null,
// CHECK-NEXT:                "const": false,
// CHECK-NEXT:                "in": false,
// CHECK-NEXT:                "out": false
// CHECK-NEXT:              }
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "returnType": {
// CHECK-NEXT:            "type": "TSTypeAnnotation",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            }
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ConditionalExpression",
// CHECK-NEXT:        "test": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "c"
// CHECK-NEXT:        },
// CHECK-NEXT:        "alternate": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "y"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "y"
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "consequent": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": {
// CHECK-NEXT:            "type": "TSTypeParameterDeclaration",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSTypeParameter",
// CHECK-NEXT:                "name": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "constraint": null,
// CHECK-NEXT:                "default": null,
// CHECK-NEXT:                "const": false,
// CHECK-NEXT:                "in": false,
// CHECK-NEXT:                "out": false
// CHECK-NEXT:              }
// CHECK-NEXT:            ]
// CHECK-NEXT:          },
// CHECK-NEXT:          "returnType": {
// CHECK-NEXT:            "type": "TSTypeAnnotation",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            }
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "ConditionalExpression",
// CHECK-NEXT:        "test": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "c"
// CHECK-NEXT:        },
// CHECK-NEXT:        "alternate": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "y"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "y"
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "consequent": {
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "x"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "returnType": {
// CHECK-NEXT:            "type": "TSTypeAnnotation",
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            }
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": true
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "TSTypeAssertion",
// CHECK-NEXT:        "typeAnnotation": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "T"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "x"
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "TSTypeAssertion",
// CHECK-NEXT:        "typeAnnotation": {
// CHECK-NEXT:          "type": "TSTypeReference",
// CHECK-NEXT:          "typeName": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "T"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": {
// CHECK-NEXT:          "type": "MemberExpression",
// CHECK-NEXT:          "object": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "property": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "y"
// CHECK-NEXT:          },
// CHECK-NEXT:          "computed": false
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "CallExpression",
// CHECK-NEXT:        "callee": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "async"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeArguments": {
// CHECK-NEXT:          "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "arguments": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
