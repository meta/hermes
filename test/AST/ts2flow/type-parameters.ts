/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -parse-ts -dump-transpiled-ast -pretty -script %s | %FileCheckOrRegen %s --match-full-lines

type A<T> = B<T, number>;
type F = <T>(x: T) => T;
function f<T extends number, U = string>() {}
class C<T> extends D<T> {
  #private: T;
}
new C<number>();
f<number, string>();
type G<in T, out U, in out V, const W> = T;

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TypeAlias",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "A"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": {
// CHECK-NEXT:        "type": "TypeParameterDeclaration",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "T",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "right": {
// CHECK-NEXT:        "type": "GenericTypeAnnotation",
// CHECK-NEXT:        "id": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "B"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": {
// CHECK-NEXT:          "type": "TypeParameterInstantiation",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "GenericTypeAnnotation",
// CHECK-NEXT:              "id": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            },
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "NumberTypeAnnotation"
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        }
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TypeAlias",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "F"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "right": {
// CHECK-NEXT:        "type": "FunctionTypeAnnotation",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "FunctionTypeParam",
// CHECK-NEXT:            "name": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "x"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "GenericTypeAnnotation",
// CHECK-NEXT:              "id": {
// CHECK-NEXT:                "type": "Identifier",
// CHECK-NEXT:                "name": "T"
// CHECK-NEXT:              },
// CHECK-NEXT:              "typeParameters": null
// CHECK-NEXT:            },
// CHECK-NEXT:            "optional": false
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "this": null,
// CHECK-NEXT:        "returnType": {
// CHECK-NEXT:          "type": "GenericTypeAnnotation",
// CHECK-NEXT:          "id": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "T"
// CHECK-NEXT:          },
// CHECK-NEXT:          "typeParameters": null
// CHECK-NEXT:        },
// CHECK-NEXT:        "rest": null,
// CHECK-NEXT:        "typeParameters": {
// CHECK-NEXT:          "type": "TypeParameterDeclaration",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "TypeParameter",
// CHECK-NEXT:              "name": "T",
// CHECK-NEXT:              "bound": null,
// CHECK-NEXT:              "variance": null,
// CHECK-NEXT:              "default": null
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        }
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "FunctionDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "f"
// CHECK-NEXT:      },
// CHECK-NEXT:      "params": [],
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "BlockStatement",
// CHECK-NEXT:        "body": []
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": {
// CHECK-NEXT:        "type": "TypeParameterDeclaration",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "T",
// CHECK-NEXT:            "bound": {
// CHECK-NEXT:              "type": "TypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "NumberTypeAnnotation"
// CHECK-NEXT:              }
// CHECK-NEXT:            },
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": null,
// CHECK-NEXT:            "usesExtendsBound": true
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "U",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": {
// CHECK-NEXT:              "type": "StringTypeAnnotation"
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "generator": false,
// CHECK-NEXT:      "async": false
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ClassDeclaration",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "C"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": {
// CHECK-NEXT:        "type": "TypeParameterDeclaration",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "T",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "superClass": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "D"
// CHECK-NEXT:      },
// CHECK-NEXT:      "superTypeArguments": {
// CHECK-NEXT:        "type": "TypeParameterInstantiation",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "GenericTypeAnnotation",
// CHECK-NEXT:            "id": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "T"
// CHECK-NEXT:            },
// CHECK-NEXT:            "typeParameters": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "body": {
// CHECK-NEXT:        "type": "ClassBody",
// CHECK-NEXT:        "body": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "ClassPrivateProperty",
// CHECK-NEXT:            "key": {
// CHECK-NEXT:              "type": "Identifier",
// CHECK-NEXT:              "name": "private"
// CHECK-NEXT:            },
// CHECK-NEXT:            "value": null,
// CHECK-NEXT:            "static": false,
// CHECK-NEXT:            "declare": false,
// CHECK-NEXT:            "typeAnnotation": {
// CHECK-NEXT:              "type": "TypeAnnotation",
// CHECK-NEXT:              "typeAnnotation": {
// CHECK-NEXT:                "type": "GenericTypeAnnotation",
// CHECK-NEXT:                "id": {
// CHECK-NEXT:                  "type": "Identifier",
// CHECK-NEXT:                  "name": "T"
// CHECK-NEXT:                },
// CHECK-NEXT:                "typeParameters": null
// CHECK-NEXT:              }
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "NewExpression",
// CHECK-NEXT:        "callee": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "C"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeArguments": {
// CHECK-NEXT:          "type": "TypeParameterInstantiation",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "NumberTypeAnnotation"
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "arguments": []
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExpressionStatement",
// CHECK-NEXT:      "expression": {
// CHECK-NEXT:        "type": "CallExpression",
// CHECK-NEXT:        "callee": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "f"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeArguments": {
// CHECK-NEXT:          "type": "TypeParameterInstantiation",
// CHECK-NEXT:          "params": [
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "NumberTypeAnnotation"
// CHECK-NEXT:            },
// CHECK-NEXT:            {
// CHECK-NEXT:              "type": "StringTypeAnnotation"
// CHECK-NEXT:            }
// CHECK-NEXT:          ]
// CHECK-NEXT:        },
// CHECK-NEXT:        "arguments": []
// CHECK-NEXT:      },
// CHECK-NEXT:      "directive": null
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TypeAlias",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "G"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": {
// CHECK-NEXT:        "type": "TypeParameterDeclaration",
// CHECK-NEXT:        "params": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "T",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": {
// CHECK-NEXT:              "type": "Variance",
// CHECK-NEXT:              "kind": "in"
// CHECK-NEXT:            },
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "U",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": {
// CHECK-NEXT:              "type": "Variance",
// CHECK-NEXT:              "kind": "out"
// CHECK-NEXT:            },
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "V",
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TypeParameter",
// CHECK-NEXT:            "name": "W",
// CHECK-NEXT:            "const": true,
// CHECK-NEXT:            "bound": null,
// CHECK-NEXT:            "variance": null,
// CHECK-NEXT:            "default": null
// CHECK-NEXT:          }
// CHECK-NEXT:        ]
// CHECK-NEXT:      },
// CHECK-NEXT:      "right": {
// CHECK-NEXT:        "type": "GenericTypeAnnotation",
// CHECK-NEXT:        "id": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "T"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": null
// CHECK-NEXT:      }
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
