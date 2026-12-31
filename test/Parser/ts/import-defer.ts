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

import defer * as ns from "m";
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSDeferredImport",
// CHECK-NEXT:       "import": {
// CHECK-NEXT:         "type": "ImportDeclaration",
// CHECK-NEXT:         "specifiers": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "ImportNamespaceSpecifier",
// CHECK-NEXT:             "local": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "ns"
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ],
// CHECK-NEXT:         "source": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         },
// CHECK-NEXT:         "attributes": [],
// CHECK-NEXT:         "importKind": "value"
// CHECK-NEXT:       }
// CHECK-NEXT:     },

import defer
* as ns2 from "m";
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSDeferredImport",
// CHECK-NEXT:       "import": {
// CHECK-NEXT:         "type": "ImportDeclaration",
// CHECK-NEXT:         "specifiers": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "ImportNamespaceSpecifier",
// CHECK-NEXT:             "local": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "ns2"
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ],
// CHECK-NEXT:         "source": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         },
// CHECK-NEXT:         "attributes": [],
// CHECK-NEXT:         "importKind": "value"
// CHECK-NEXT:       }
// CHECK-NEXT:     },

import.defer("m", {});
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "TSDeferredImport",
// CHECK-NEXT:         "import": {
// CHECK-NEXT:           "type": "ImportExpression",
// CHECK-NEXT:           "source": {
// CHECK-NEXT:             "type": "StringLiteral",
// CHECK-NEXT:             "value": "m"
// CHECK-NEXT:           },
// CHECK-NEXT:           "options": {
// CHECK-NEXT:             "type": "ObjectExpression",
// CHECK-NEXT:             "properties": []
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     },

// These are names.
import defer from "m";
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ImportDeclaration",
// CHECK-NEXT:       "specifiers": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "ImportDefaultSpecifier",
// CHECK-NEXT:           "local": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "defer"
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "source": {
// CHECK-NEXT:         "type": "StringLiteral",
// CHECK-NEXT:         "value": "m"
// CHECK-NEXT:       },
// CHECK-NEXT:       "attributes": [],
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     },

import defer, * as a from "m";
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ImportDeclaration",
// CHECK-NEXT:       "specifiers": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "ImportDefaultSpecifier",
// CHECK-NEXT:           "local": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "defer"
// CHECK-NEXT:           }
// CHECK-NEXT:         },
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "ImportNamespaceSpecifier",
// CHECK-NEXT:           "local": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "a"
// CHECK-NEXT:           }
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "source": {
// CHECK-NEXT:         "type": "StringLiteral",
// CHECK-NEXT:         "value": "m"
// CHECK-NEXT:       },
// CHECK-NEXT:       "attributes": [],
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     },

import defer = a.b;
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "defer"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSQualifiedName",
// CHECK-NEXT:         "left": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "a"
// CHECK-NEXT:         },
// CHECK-NEXT:         "right": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "b"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
