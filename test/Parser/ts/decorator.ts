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

@d declare class A {}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSAmbientDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "ClassDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "A"
// CHECK-NEXT:         },
// CHECK-NEXT:         "superClass": null,
// CHECK-NEXT:         "decorators": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "Decorator",
// CHECK-NEXT:             "expression": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "d"
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ],
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "ClassBody",
// CHECK-NEXT:           "body": []
// CHECK-NEXT:         }
// CHECK-NEXT:       }
// CHECK-NEXT:     },

@d export declare abstract class A {}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExportNamedDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSAmbientDeclaration",
// CHECK-NEXT:         "declaration": {
// CHECK-NEXT:           "type": "ClassDeclaration",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "A"
// CHECK-NEXT:           },
// CHECK-NEXT:           "superClass": null,
// CHECK-NEXT:           "decorators": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "Decorator",
// CHECK-NEXT:               "expression": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "d"
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "body": {
// CHECK-NEXT:             "type": "ClassBody",
// CHECK-NEXT:             "body": []
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "specifiers": [],
// CHECK-NEXT:       "source": null,
// CHECK-NEXT:       "exportKind": "value"
// CHECK-NEXT:     },

export @d declare class A {}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExportNamedDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSAmbientDeclaration",
// CHECK-NEXT:         "declaration": {
// CHECK-NEXT:           "type": "ClassDeclaration",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "A"
// CHECK-NEXT:           },
// CHECK-NEXT:           "superClass": null,
// CHECK-NEXT:           "decorators": [
// CHECK-NEXT:             {
// CHECK-NEXT:               "type": "Decorator",
// CHECK-NEXT:               "expression": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "d"
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           ],
// CHECK-NEXT:           "body": {
// CHECK-NEXT:             "type": "ClassBody",
// CHECK-NEXT:             "body": []
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "specifiers": [],
// CHECK-NEXT:       "source": null,
// CHECK-NEXT:       "exportKind": "value"
// CHECK-NEXT:     },

@d.e!.f<T>()! class A {}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ClassDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "superClass": null,
// CHECK-NEXT:       "decorators": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "Decorator",
// CHECK-NEXT:           "expression": {
// CHECK-NEXT:             "type": "TSNonNullExpression",
// CHECK-NEXT:             "expression": {
// CHECK-NEXT:               "type": "CallExpression",
// CHECK-NEXT:               "callee": {
// CHECK-NEXT:                 "type": "MemberExpression",
// CHECK-NEXT:                 "object": {
// CHECK-NEXT:                   "type": "TSNonNullExpression",
// CHECK-NEXT:                   "expression": {
// CHECK-NEXT:                     "type": "MemberExpression",
// CHECK-NEXT:                     "object": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "d"
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "property": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "e"
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "computed": false
// CHECK-NEXT:                   }
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "property": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "f"
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "computed": false
// CHECK-NEXT:               },
// CHECK-NEXT:               "typeArguments": {
// CHECK-NEXT:                 "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:                 "params": [
// CHECK-NEXT:                   {
// CHECK-NEXT:                     "type": "TSTypeReference",
// CHECK-NEXT:                     "typeName": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "T"
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "typeParameters": null
// CHECK-NEXT:                   }
// CHECK-NEXT:                 ]
// CHECK-NEXT:               },
// CHECK-NEXT:               "arguments": []
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "body": {
// CHECK-NEXT:         "type": "ClassBody",
// CHECK-NEXT:         "body": []
// CHECK-NEXT:       }
// CHECK-NEXT:     },

@d<T>
class A {
  @d! x;
}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ClassDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "superClass": null,
// CHECK-NEXT:       "decorators": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "Decorator",
// CHECK-NEXT:           "expression": {
// CHECK-NEXT:             "type": "TSInstantiationExpression",
// CHECK-NEXT:             "expression": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "d"
// CHECK-NEXT:             },
// CHECK-NEXT:             "typeParameters": {
// CHECK-NEXT:               "type": "TSTypeParameterInstantiation",
// CHECK-NEXT:               "params": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "T"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 }
// CHECK-NEXT:               ]
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "body": {
// CHECK-NEXT:         "type": "ClassBody",
// CHECK-NEXT:         "body": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "ClassProperty",
// CHECK-NEXT:             "key": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "x"
// CHECK-NEXT:             },
// CHECK-NEXT:             "value": null,
// CHECK-NEXT:             "computed": false,
// CHECK-NEXT:             "static": false,
// CHECK-NEXT:             "decorators": [
// CHECK-NEXT:               {
// CHECK-NEXT:                 "type": "Decorator",
// CHECK-NEXT:                 "expression": {
// CHECK-NEXT:                   "type": "TSNonNullExpression",
// CHECK-NEXT:                   "expression": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "d"
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               }
// CHECK-NEXT:             ],
// CHECK-NEXT:             "declare": false,
// CHECK-NEXT:             "tsModifiers": {
// CHECK-NEXT:               "type": "TSModifiers",
// CHECK-NEXT:               "accessibility": null,
// CHECK-NEXT:               "readonly": false,
// CHECK-NEXT:               "override": false,
// CHECK-NEXT:               "abstract": false,
// CHECK-NEXT:               "definite": false,
// CHECK-NEXT:               "accessor": false
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
