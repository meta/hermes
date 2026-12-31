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

class A {
  constructor(@d x: T, @e() @f private y?) {}
  m(@d {x}, @e ...y) {}
}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ClassDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "superClass": null,
// CHECK-NEXT:       "body": {
// CHECK-NEXT:         "type": "ClassBody",
// CHECK-NEXT:         "body": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "MethodDefinition",
// CHECK-NEXT:             "key": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "constructor"
// CHECK-NEXT:             },
// CHECK-NEXT:             "value": {
// CHECK-NEXT:               "type": "FunctionExpression",
// CHECK-NEXT:               "id": null,
// CHECK-NEXT:               "params": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSDecoratedParameter",
// CHECK-NEXT:                   "decorators": [
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "Identifier",
// CHECK-NEXT:                         "name": "d"
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   ],
// CHECK-NEXT:                   "parameter": {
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
// CHECK-NEXT:                 },
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSDecoratedParameter",
// CHECK-NEXT:                   "decorators": [
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "CallExpression",
// CHECK-NEXT:                         "callee": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "e"
// CHECK-NEXT:                         },
// CHECK-NEXT:                         "arguments": []
// CHECK-NEXT:                       }
// CHECK-NEXT:                     },
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "Identifier",
// CHECK-NEXT:                         "name": "f"
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   ],
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "TSParameterProperty",
// CHECK-NEXT:                     "parameter": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "y",
// CHECK-NEXT:                       "optional": true
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "accessibility": "private",
// CHECK-NEXT:                     "readonly": false,
// CHECK-NEXT:                     "static": false,
// CHECK-NEXT:                     "export": false,
// CHECK-NEXT:                     "override": false
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               ],
// CHECK-NEXT:               "body": {
// CHECK-NEXT:                 "type": "BlockStatement",
// CHECK-NEXT:                 "body": []
// CHECK-NEXT:               },
// CHECK-NEXT:               "generator": false,
// CHECK-NEXT:               "async": false
// CHECK-NEXT:             },
// CHECK-NEXT:             "kind": "constructor",
// CHECK-NEXT:             "computed": false,
// CHECK-NEXT:             "static": false
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "MethodDefinition",
// CHECK-NEXT:             "key": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "m"
// CHECK-NEXT:             },
// CHECK-NEXT:             "value": {
// CHECK-NEXT:               "type": "FunctionExpression",
// CHECK-NEXT:               "id": null,
// CHECK-NEXT:               "params": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSDecoratedParameter",
// CHECK-NEXT:                   "decorators": [
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "Identifier",
// CHECK-NEXT:                         "name": "d"
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   ],
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "ObjectPattern",
// CHECK-NEXT:                     "properties": [
// CHECK-NEXT:                       {
// CHECK-NEXT:                         "type": "Property",
// CHECK-NEXT:                         "key": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "x"
// CHECK-NEXT:                         },
// CHECK-NEXT:                         "value": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "x"
// CHECK-NEXT:                         },
// CHECK-NEXT:                         "kind": "init",
// CHECK-NEXT:                         "computed": false,
// CHECK-NEXT:                         "method": false,
// CHECK-NEXT:                         "shorthand": true
// CHECK-NEXT:                       }
// CHECK-NEXT:                     ]
// CHECK-NEXT:                   }
// CHECK-NEXT:                 },
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSDecoratedParameter",
// CHECK-NEXT:                   "decorators": [
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "Identifier",
// CHECK-NEXT:                         "name": "e"
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   ],
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "RestElement",
// CHECK-NEXT:                     "argument": {
// CHECK-NEXT:                       "type": "Identifier",
// CHECK-NEXT:                       "name": "y"
// CHECK-NEXT:                     }
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               ],
// CHECK-NEXT:               "body": {
// CHECK-NEXT:                 "type": "BlockStatement",
// CHECK-NEXT:                 "body": []
// CHECK-NEXT:               },
// CHECK-NEXT:               "generator": false,
// CHECK-NEXT:               "async": false
// CHECK-NEXT:             },
// CHECK-NEXT:             "kind": "method",
// CHECK-NEXT:             "computed": false,
// CHECK-NEXT:             "static": false
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },

// `await` belongs to the function around the class.
async function f() {
  class B { set x(@d(await e) y) {} }
}
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "FunctionDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "f"
// CHECK-NEXT:       },
// CHECK-NEXT:       "params": [],
// CHECK-NEXT:       "body": {
// CHECK-NEXT:         "type": "BlockStatement",
// CHECK-NEXT:         "body": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "ClassDeclaration",
// CHECK-NEXT:             "id": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "B"
// CHECK-NEXT:             },
// CHECK-NEXT:             "superClass": null,
// CHECK-NEXT:             "body": {
// CHECK-NEXT:               "type": "ClassBody",
// CHECK-NEXT:               "body": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "MethodDefinition",
// CHECK-NEXT:                   "key": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "x"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "value": {
// CHECK-NEXT:                     "type": "FunctionExpression",
// CHECK-NEXT:                     "id": null,
// CHECK-NEXT:                     "params": [
// CHECK-NEXT:                       {
// CHECK-NEXT:                         "type": "TSDecoratedParameter",
// CHECK-NEXT:                         "decorators": [
// CHECK-NEXT:                           {
// CHECK-NEXT:                             "type": "Decorator",
// CHECK-NEXT:                             "expression": {
// CHECK-NEXT:                               "type": "CallExpression",
// CHECK-NEXT:                               "callee": {
// CHECK-NEXT:                                 "type": "Identifier",
// CHECK-NEXT:                                 "name": "d"
// CHECK-NEXT:                               },
// CHECK-NEXT:                               "arguments": [
// CHECK-NEXT:                                 {
// CHECK-NEXT:                                   "type": "AwaitExpression",
// CHECK-NEXT:                                   "argument": {
// CHECK-NEXT:                                     "type": "Identifier",
// CHECK-NEXT:                                     "name": "e"
// CHECK-NEXT:                                   }
// CHECK-NEXT:                                 }
// CHECK-NEXT:                               ]
// CHECK-NEXT:                             }
// CHECK-NEXT:                           }
// CHECK-NEXT:                         ],
// CHECK-NEXT:                         "parameter": {
// CHECK-NEXT:                           "type": "Identifier",
// CHECK-NEXT:                           "name": "y"
// CHECK-NEXT:                         }
// CHECK-NEXT:                       }
// CHECK-NEXT:                     ],
// CHECK-NEXT:                     "body": {
// CHECK-NEXT:                       "type": "BlockStatement",
// CHECK-NEXT:                       "body": []
// CHECK-NEXT:                     },
// CHECK-NEXT:                     "generator": false,
// CHECK-NEXT:                     "async": false
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "kind": "set",
// CHECK-NEXT:                   "computed": false,
// CHECK-NEXT:                   "static": false
// CHECK-NEXT:                 }
// CHECK-NEXT:               ]
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       },
// CHECK-NEXT:       "generator": false,
// CHECK-NEXT:       "async": true
// CHECK-NEXT:     },

// Here, `await` is a name.
(async function(@await x) {});
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "FunctionExpression",
// CHECK-NEXT:         "id": null,
// CHECK-NEXT:         "params": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSDecoratedParameter",
// CHECK-NEXT:             "decorators": [
// CHECK-NEXT:               {
// CHECK-NEXT:                 "type": "Decorator",
// CHECK-NEXT:                 "expression": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "await"
// CHECK-NEXT:                 }
// CHECK-NEXT:               }
// CHECK-NEXT:             ],
// CHECK-NEXT:             "parameter": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "x"
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ],
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "BlockStatement",
// CHECK-NEXT:           "body": []
// CHECK-NEXT:         },
// CHECK-NEXT:         "generator": false,
// CHECK-NEXT:         "async": true
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     },

({m(@d x) {}});
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "ObjectExpression",
// CHECK-NEXT:         "properties": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "Property",
// CHECK-NEXT:             "key": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "m"
// CHECK-NEXT:             },
// CHECK-NEXT:             "value": {
// CHECK-NEXT:               "type": "FunctionExpression",
// CHECK-NEXT:               "id": null,
// CHECK-NEXT:               "params": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSDecoratedParameter",
// CHECK-NEXT:                   "decorators": [
// CHECK-NEXT:                     {
// CHECK-NEXT:                       "type": "Decorator",
// CHECK-NEXT:                       "expression": {
// CHECK-NEXT:                         "type": "Identifier",
// CHECK-NEXT:                         "name": "d"
// CHECK-NEXT:                       }
// CHECK-NEXT:                     }
// CHECK-NEXT:                   ],
// CHECK-NEXT:                   "parameter": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "x"
// CHECK-NEXT:                   }
// CHECK-NEXT:                 }
// CHECK-NEXT:               ],
// CHECK-NEXT:               "body": {
// CHECK-NEXT:                 "type": "BlockStatement",
// CHECK-NEXT:                 "body": []
// CHECK-NEXT:               },
// CHECK-NEXT:               "generator": false,
// CHECK-NEXT:               "async": false
// CHECK-NEXT:             },
// CHECK-NEXT:             "kind": "init",
// CHECK-NEXT:             "computed": false,
// CHECK-NEXT:             "method": true,
// CHECK-NEXT:             "shorthand": false
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
