/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// The return type is the function type in the parentheses.
(x): (() => number) => x;
// The body is another arrow function.
(x): ((a: number) => b) => y => x;
// Function types without parentheses around them.
(x): (a) => b => x;
(x): ({a}, ...b) => c => x;
(x): new (a: number) => b => x;
(x): (a) => ((b) => c) => y => x;
// Other types in parentheses.
(x): (string | null) => x;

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
// CHECK-NEXT:            "type": "TSFunctionType",
// CHECK-NEXT:            "params": [],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSNumberKeyword"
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
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "y"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TSTypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSFunctionType",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "a",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeAnnotation",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSNumberKeyword"
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "b"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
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
// CHECK-NEXT:            "type": "TSFunctionType",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "a"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "b"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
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
// CHECK-NEXT:            "type": "TSFunctionType",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "ObjectPattern",
// CHECK-NEXT:                "properties": [
// CHECK-NEXT:                  {
// CHECK-NEXT:                    "type": "Property",
// CHECK-NEXT:                    "key": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "a"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "value": {
// CHECK-NEXT:                      "type": "Identifier",
// CHECK-NEXT:                      "name": "a"
// CHECK-NEXT:                    },
// CHECK-NEXT:                    "kind": "init",
// CHECK-NEXT:                    "computed": false,
// CHECK-NEXT:                    "method": false,
// CHECK-NEXT:                    "shorthand": true
// CHECK-NEXT:                  }
// CHECK-NEXT:                ]
// CHECK-NEXT:              },
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "RestElement",
// CHECK-NEXT:                "argument": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "b"
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "c"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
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
// CHECK-NEXT:            "type": "TSConstructorType",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "a",
// CHECK-NEXT:                "typeAnnotation": {
// CHECK-NEXT:                  "type": "TSTypeAnnotation",
// CHECK-NEXT:                  "typeAnnotation": {
// CHECK-NEXT:                    "type": "TSNumberKeyword"
// CHECK-NEXT:                  }
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSTypeReference",
// CHECK-NEXT:              "typeName": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "b"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null,
// CHECK-NEXT:            "abstract": false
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
// CHECK-NEXT:          "type": "ArrowFunctionExpression",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "y"
// CHECK-NEXT:            }
// CHECK-NEXT:          ],
// CHECK-NEXT:          "body": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "expression": true,
// CHECK-NEXT:          "async": false
// CHECK-NEXT:        },
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "TSTypeAnnotation",
// CHECK-NEXT:          "typeAnnotation": {
// CHECK-NEXT:            "type": "TSFunctionType",
// CHECK-NEXT:            "params": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "a"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "returnType": {
// CHECK-NEXT:              "type": "TSFunctionType",
// CHECK-NEXT:              "params": [
// CHECK-NEXT:                {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "b"
// CHECK-NEXT:                }
// CHECK-NEXT:              ],
// CHECK-NEXT:              "returnType": {
// CHECK-NEXT:                "type": "TSTypeReference",
// CHECK-NEXT:                "typeName": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "c"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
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
// CHECK-NEXT:            "type": "TSUnionType",
// CHECK-NEXT:            "types": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSStringKeyword"
// CHECK-NEXT:              },
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "TSLiteralType",
// CHECK-NEXT:                "literal": {
// CHECK-NEXT:                  "type": "NullLiteral"
// CHECK-NEXT:                }
// CHECK-NEXT:              }
// CHECK-NEXT:            ]
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        "expression": true,
// CHECK-NEXT:        "async": false
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
