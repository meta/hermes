/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheck %s --match-full-lines
// RUN: printf '"use strict"; import a = static.yield;' | %hermesc -parse-ts -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=STRICT

// Words that are only reserved in strict mode are allowed as names.
// STRICT: "moduleReference":{"type":"TSQualifiedName","left":{"type":"Identifier","name":"static"},"right":{"type":"Identifier","name":"yield"}}

// CHECK-LABEL: {
// CHECK-NEXT:   "type": "Program",
// CHECK-NEXT:   "body": [

import a = require("m");
import b = a.b.c;
export import c = a;
import type d = require("m");
import type = require("m");
import type from = require("m");
export = a;
export as namespace N;
export default interface A {}
// This is a regular expression.
/x/;
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "a"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSExternalModuleReference",
// CHECK-NEXT:         "expression": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "b"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSQualifiedName",
// CHECK-NEXT:         "left": {
// CHECK-NEXT:           "type": "TSQualifiedName",
// CHECK-NEXT:           "left": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "a"
// CHECK-NEXT:           },
// CHECK-NEXT:           "right": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "b"
// CHECK-NEXT:           }
// CHECK-NEXT:         },
// CHECK-NEXT:         "right": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "c"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExportNamedDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "c"
// CHECK-NEXT:         },
// CHECK-NEXT:         "moduleReference": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "a"
// CHECK-NEXT:         },
// CHECK-NEXT:         "importKind": "value"
// CHECK-NEXT:       },
// CHECK-NEXT:       "specifiers": [],
// CHECK-NEXT:       "source": null,
// CHECK-NEXT:       "exportKind": "value"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "d"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSExternalModuleReference",
// CHECK-NEXT:         "expression": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "type"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "type"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSExternalModuleReference",
// CHECK-NEXT:         "expression": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSImportEqualsDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "from"
// CHECK-NEXT:       },
// CHECK-NEXT:       "moduleReference": {
// CHECK-NEXT:         "type": "TSExternalModuleReference",
// CHECK-NEXT:         "expression": {
// CHECK-NEXT:           "type": "StringLiteral",
// CHECK-NEXT:           "value": "m"
// CHECK-NEXT:         }
// CHECK-NEXT:       },
// CHECK-NEXT:       "importKind": "type"
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSExportAssignment",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "a"
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSNamespaceExportDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "N"
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExportDefaultDeclaration",
// CHECK-NEXT:       "declaration": {
// CHECK-NEXT:         "type": "TSInterfaceDeclaration",
// CHECK-NEXT:         "id": {
// CHECK-NEXT:           "type": "Identifier",
// CHECK-NEXT:           "name": "A"
// CHECK-NEXT:         },
// CHECK-NEXT:         "body": {
// CHECK-NEXT:           "type": "TSInterfaceBody",
// CHECK-NEXT:           "body": []
// CHECK-NEXT:         },
// CHECK-NEXT:         "extends": [],
// CHECK-NEXT:         "typeParameters": null
// CHECK-NEXT:       }
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "RegExpLiteral",
// CHECK-NEXT:         "pattern": "x",
// CHECK-NEXT:         "flags": ""
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     },

// This is a name.
import type, {e} from "m";
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ImportDeclaration",
// CHECK-NEXT:       "specifiers": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "ImportDefaultSpecifier",
// CHECK-NEXT:           "local": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "type"
// CHECK-NEXT:           }
// CHECK-NEXT:         },
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "ImportSpecifier",
// CHECK-NEXT:           "imported": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "e"
// CHECK-NEXT:           },
// CHECK-NEXT:           "local": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "e"
// CHECK-NEXT:           },
// CHECK-NEXT:           "importKind": "value"
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "source": {
// CHECK-NEXT:         "type": "StringLiteral",
// CHECK-NEXT:         "value": "m"
// CHECK-NEXT:       },
// CHECK-NEXT:       "attributes": [],
// CHECK-NEXT:       "importKind": "value"
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
