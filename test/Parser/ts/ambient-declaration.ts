/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheck %s --match-full-lines

// CHECK-LABEL: {
// CHECK-NEXT:   "type": "Program",
// CHECK-NEXT:   "body": [

declare let x: T;
declare const y: T, z;
declare const {a}: T;
export declare function f(): T;
declare abstract class A { m(): T; }
declare const enum E {}
declare namespace N.M {
  const x: T;
  export default y;
}
declare module "m";
declare module "m" {}
declare global {}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "VariableDeclaration",
// CHECK-NEXT:         "kind": "let",
// CHECK-NEXT:         "declarations": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "VariableDeclarator",
// CHECK-NEXT:             "init": null,
// CHECK-NEXT:             "id": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "x",
// CHECK-NEXT:               "typeAnnotation": {
// CHECK-NEXT:                 "type": "TSTypeAnnotation",
// CHECK-NEXT:                 "typeAnnotation": {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "T"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 }
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "VariableDeclaration",
// CHECK-NEXT:         "kind": "const",
// CHECK-NEXT:         "declarations": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "VariableDeclarator",
// CHECK-NEXT:             "init": null,
// CHECK-NEXT:             "id": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "y",
// CHECK-NEXT:               "typeAnnotation": {
// CHECK-NEXT:                 "type": "TSTypeAnnotation",
// CHECK-NEXT:                 "typeAnnotation": {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "T"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 }
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "VariableDeclarator",
// CHECK-NEXT:             "init": null,
// CHECK-NEXT:             "id": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "z"
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "VariableDeclaration",
// CHECK-NEXT:         "kind": "const",
// CHECK-NEXT:         "declarations": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "VariableDeclarator",
// CHECK-NEXT:             "init": null,
// CHECK-NEXT:             "id": {
// CHECK-NEXT:               "type": "ObjectPattern",
// CHECK-NEXT:               "properties": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "Property",
// CHECK-NEXT:                   "key": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "a"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "value": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "a"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "kind": "init",
// CHECK-NEXT:                   "computed": false,
// CHECK-NEXT:                   "method": false,
// CHECK-NEXT:                   "shorthand": true
// CHECK-NEXT:                 }
// CHECK-NEXT:               ],
// CHECK-NEXT:               "typeAnnotation": {
// CHECK-NEXT:                 "type": "TSTypeAnnotation",
// CHECK-NEXT:                 "typeAnnotation": {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "T"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 }
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExportNamedDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSAmbientDeclaration",
// CHECK-NEXT:         "declaration": {
// CHECK-NEXT:           "type": "TSDeclareFunction",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "f"
// CHECK-NEXT:           },
// CHECK-NEXT:           "params": [],
// CHECK-NEXT:           "typeParameters": null,
// CHECK-NEXT:           "returnType": {
// CHECK-NEXT:             "type": "TSTypeAnnotation",
// CHECK-NEXT:             "typeAnnotation": {
// CHECK-NEXT:               "type": "TSTypeReference",
// CHECK-NEXT:               "typeName": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "T"
// CHECK-NEXT:               },
// CHECK-NEXT:               "typeParameters": null
// CHECK-NEXT:             }
// CHECK-NEXT:           },
// CHECK-NEXT:           "generator": false,
// CHECK-NEXT:           "async": false
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "specifiers": [],
// CHECK-NEXT:       "source": null,
// CHECK-NEXT:       "exportKind": "value"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "ClassDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "A"
// CHECK-NEXT:         },
// CHECK-NEXT:         "superClass": null,
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "ClassBody",
// CHECK-NEXT:           "body": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "TSDeclareMethod",
// CHECK-NEXT:               "key": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "m"
// CHECK-NEXT:               },
// CHECK-NEXT:               "value": {
// CHECK-NEXT:                 "type": "TSDeclareFunction",
// CHECK-NEXT:                 "id": null,
// CHECK-NEXT:                 "params": [],
// CHECK-NEXT:                 "typeParameters": null,
// CHECK-NEXT:                 "returnType": {
// CHECK-NEXT:                   "type": "TSTypeAnnotation",
// CHECK-NEXT:                   "typeAnnotation": {
// CHECK-NEXT:                     "type": "TSTypeReference",
// CHECK-NEXT:                     "typeName": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "T"
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "typeParameters": null
// CHECK-NEXT:                   }
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "generator": false,
// CHECK-NEXT:                 "async": false
// CHECK-NEXT:               },
// CHECK-NEXT:               "kind": "method",
// CHECK-NEXT:               "computed": false,
// CHECK-NEXT:               "static": false,
// CHECK-NEXT:               "optional": false,
// CHECK-NEXT:               "decorators": [],
// CHECK-NEXT:               "tsModifiers": {
// CHECK-NEXT:                 "type": "TSModifiers",
// CHECK-NEXT:                 "accessibility": null,
// CHECK-NEXT:                 "readonly": false,
// CHECK-NEXT:                 "override": false,
// CHECK-NEXT:                 "abstract": false,
// CHECK-NEXT:                 "definite": false,
// CHECK-NEXT:                 "accessor": false
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           ]
// CHECK-NEXT:         }
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSEnumDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "E"
// CHECK-NEXT:         },
// CHECK-NEXT:         "members": [],
// CHECK-NEXT:         "const": true
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSModuleDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "TSQualifiedName",
// CHECK-NEXT:           "left": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "N"
// CHECK-NEXT:           },
// CHECK-NEXT:           "right": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "M"
// CHECK-NEXT:           }
// CHECK-NEXT:         },
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "TSModuleBlock",
// CHECK-NEXT:           "body": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "VariableDeclaration",
// CHECK-NEXT:               "kind": "const",
// CHECK-NEXT:               "declarations": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "VariableDeclarator",
// CHECK-NEXT:                   "init": null,
// CHECK-NEXT:                   "id": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "x",
// CHECK-NEXT:                     "typeAnnotation": {
// CHECK-NEXT:                       "type": "TSTypeAnnotation",
// CHECK-NEXT:                       "typeAnnotation": {
// CHECK-NEXT:                         "type": "TSTypeReference",
// CHECK-NEXT:                         "typeName": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "T"
// CHECK-NEXT:                         },
// CHECK-NEXT:                         "typeParameters": null
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               ]
// CHECK-NEXT:             },
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "ExportDefaultDeclaration",
// CHECK-NEXT:               "declaration": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "y"
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           ]
// CHECK-NEXT:         },
// CHECK-NEXT:         "kind": "namespace"
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSModuleDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         },
// CHECK-NEXT:         "body": null,
// CHECK-NEXT:         "kind": "module"
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSModuleDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         },
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "TSModuleBlock",
// CHECK-NEXT:           "body": []
// CHECK-NEXT:         },
// CHECK-NEXT:         "kind": "module"
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSModuleDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "global"
// CHECK-NEXT:         },
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "TSModuleBlock",
// CHECK-NEXT:           "body": []
// CHECK-NEXT:         },
// CHECK-NEXT:         "kind": "global"
// CHECK-NEXT:       }
// CHECK-NEXT:     },

// These are names.
declare
let x
declare(x);
module.global
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "declare"
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "VariableDeclaration",
// CHECK-NEXT:       "kind": "let",
// CHECK-NEXT:       "declarations": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "VariableDeclarator",
// CHECK-NEXT:           "init": null,
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "x"
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       ]
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "CallExpression",
// CHECK-NEXT:         "callee": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "declare"
// CHECK-NEXT:         },
// CHECK-NEXT:         "arguments": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "x"
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "MemberExpression",
// CHECK-NEXT:         "object": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "module"
// CHECK-NEXT:         },
// CHECK-NEXT:         "property": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "global"
// CHECK-NEXT:         },
// CHECK-NEXT:         "computed": false
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
