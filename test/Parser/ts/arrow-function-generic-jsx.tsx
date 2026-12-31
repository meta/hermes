/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -parse-jsx -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// With JSX, `<T>` starts an element, and these are arrow functions.
(<T,>(x: T) => x);
(<T, U>(x: T): U => x);
(<T extends A>(x: T) => x);
(<T = A>(x: T) => x);
(async <T,>(x: T) => x);
(async <T extends A>(x: T) => x);
(async <T = A>(x: T): T => x);

// Elements with an attribute called `extends`.
(<a extends>(x)</a>);
(<a extends/>);
(<a extends="b"/>);
(<a>(x)</a>);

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
// CHECK-NEXT:              "constraint": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "A"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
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
// CHECK-NEXT:              "default": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "A"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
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
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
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
// CHECK-NEXT:              "constraint": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "A"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
// CHECK-NEXT:              "default": null,
// CHECK-NEXT:              "const": false,
// CHECK-NEXT:              "in": false,
// CHECK-NEXT:              "out": false
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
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
// CHECK-NEXT:              "default": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "A"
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
// CHECK-NEXT:              "name": "T"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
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
// CHECK-NEXT:        "type": "JSXElement",
// CHECK-NEXT:        "openingElement": {
// CHECK-NEXT:          "type": "JSXOpeningElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "attributes": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "JSXAttribute",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "JSXIdentifier",
// CHECK-NEXT:                "name": "extends"
// CHECK-NEXT:              },
// CHECK-NEXT:              "value": null
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "selfClosing": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "children": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "JSXText",
// CHECK-NEXT:            "value": "(x)",
// CHECK-NEXT:            "raw": "(x)"
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "closingElement": {
// CHECK-NEXT:          "type": "JSXClosingElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "JSXElement",
// CHECK-NEXT:        "openingElement": {
// CHECK-NEXT:          "type": "JSXOpeningElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "attributes": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "JSXAttribute",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "JSXIdentifier",
// CHECK-NEXT:                "name": "extends"
// CHECK-NEXT:              },
// CHECK-NEXT:              "value": null
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "selfClosing": true
// CHECK-NEXT:        },
// CHECK-NEXT:        "children": [],
// CHECK-NEXT:        "closingElement": null
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "JSXElement",
// CHECK-NEXT:        "openingElement": {
// CHECK-NEXT:          "type": "JSXOpeningElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "attributes": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "JSXAttribute",
// CHECK-NEXT:              "name": {
// CHECK-NEXT:                "type": "JSXIdentifier",
// CHECK-NEXT:                "name": "extends"
// CHECK-NEXT:              },
// CHECK-NEXT:              "value": {
// CHECK-NEXT:                "type": "JSXStringLiteral",
// CHECK-NEXT:                "value": "b",
// CHECK-NEXT:                "raw": "\"b\""
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "selfClosing": true
// CHECK-NEXT:        },
// CHECK-NEXT:        "children": [],
// CHECK-NEXT:        "closingElement": null
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "JSXElement",
// CHECK-NEXT:        "openingElement": {
// CHECK-NEXT:          "type": "JSXOpeningElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "attributes": [],
// CHECK-NEXT:          "selfClosing": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "children": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "JSXText",
// CHECK-NEXT:            "value": "(x)",
// CHECK-NEXT:            "raw": "(x)"
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "closingElement": {
// CHECK-NEXT:          "type": "JSXClosingElement",
// CHECK-NEXT:          "name": {
// CHECK-NEXT:            "type": "JSXIdentifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
