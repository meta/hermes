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

type A = [B?, ...C[]];
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "typeParameters": null,
// CHECK-NEXT:       "typeAnnotation": {
// CHECK-NEXT:         "type": "TSTupleType",
// CHECK-NEXT:         "elementTypes": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSOptionalType",
// CHECK-NEXT:             "typeAnnotation": {
// CHECK-NEXT:               "type": "TSTypeReference",
// CHECK-NEXT:               "typeName": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "B"
// CHECK-NEXT:               },
// CHECK-NEXT:               "typeParameters": null
// CHECK-NEXT:             }
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSRestType",
// CHECK-NEXT:             "typeAnnotation": {
// CHECK-NEXT:               "type": "TSArrayType",
// CHECK-NEXT:               "elementType": {
// CHECK-NEXT:                 "type": "TSTypeReference",
// CHECK-NEXT:                 "typeName": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "C"
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "typeParameters": null
// CHECK-NEXT:               }
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },

type A = [a: B, in?: C, ...c: D];
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "typeParameters": null,
// CHECK-NEXT:       "typeAnnotation": {
// CHECK-NEXT:         "type": "TSTupleType",
// CHECK-NEXT:         "elementTypes": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSNamedTupleMember",
// CHECK-NEXT:             "label": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "a"
// CHECK-NEXT:             },
// CHECK-NEXT:             "elementType": {
// CHECK-NEXT:               "type": "TSTypeReference",
// CHECK-NEXT:               "typeName": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "B"
// CHECK-NEXT:               },
// CHECK-NEXT:               "typeParameters": null
// CHECK-NEXT:             },
// CHECK-NEXT:             "optional": false
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSNamedTupleMember",
// CHECK-NEXT:             "label": {
// CHECK-NEXT:               "type": "Identifier",
// CHECK-NEXT:               "name": "in"
// CHECK-NEXT:             },
// CHECK-NEXT:             "elementType": {
// CHECK-NEXT:               "type": "TSTypeReference",
// CHECK-NEXT:               "typeName": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "C"
// CHECK-NEXT:               },
// CHECK-NEXT:               "typeParameters": null
// CHECK-NEXT:             },
// CHECK-NEXT:             "optional": true
// CHECK-NEXT:           },
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSRestType",
// CHECK-NEXT:             "typeAnnotation": {
// CHECK-NEXT:               "type": "TSNamedTupleMember",
// CHECK-NEXT:               "label": {
// CHECK-NEXT:                 "type": "Identifier",
// CHECK-NEXT:                 "name": "c"
// CHECK-NEXT:               },
// CHECK-NEXT:               "elementType": {
// CHECK-NEXT:                 "type": "TSTypeReference",
// CHECK-NEXT:                 "typeName": {
// CHECK-NEXT:                   "type": "Identifier",
// CHECK-NEXT:                   "name": "D"
// CHECK-NEXT:                 },
// CHECK-NEXT:                 "typeParameters": null
// CHECK-NEXT:               },
// CHECK-NEXT:               "optional": false
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     },

// This is a type, and not a name.
type A = [(B | C)?];
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "typeParameters": null,
// CHECK-NEXT:       "typeAnnotation": {
// CHECK-NEXT:         "type": "TSTupleType",
// CHECK-NEXT:         "elementTypes": [
// CHECK-NEXT:           {
// CHECK-NEXT:             "type": "TSOptionalType",
// CHECK-NEXT:             "typeAnnotation": {
// CHECK-NEXT:               "type": "TSUnionType",
// CHECK-NEXT:               "types": [
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "B"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 },
// CHECK-NEXT:                 {
// CHECK-NEXT:                   "type": "TSTypeReference",
// CHECK-NEXT:                   "typeName": {
// CHECK-NEXT:                     "type": "Identifier",
// CHECK-NEXT:                     "name": "C"
// CHECK-NEXT:                   },
// CHECK-NEXT:                   "typeParameters": null
// CHECK-NEXT:                 }
// CHECK-NEXT:               ]
// CHECK-NEXT:             }
// CHECK-NEXT:           }
// CHECK-NEXT:         ]
// CHECK-NEXT:       }
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
