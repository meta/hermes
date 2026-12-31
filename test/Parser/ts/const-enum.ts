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

const enum A { 'a-b' = 1, default, ['c'] }
/x/;
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "TSEnumDeclaration",
// CHECK-NEXT:       "id": {
// CHECK-NEXT:         "type": "Identifier",
// CHECK-NEXT:         "name": "A"
// CHECK-NEXT:       },
// CHECK-NEXT:       "members": [
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "TSEnumMember",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "StringLiteral",
// CHECK-NEXT:             "value": "a-b"
// CHECK-NEXT:           },
// CHECK-NEXT:           "initializer": {
// CHECK-NEXT:             "type": "NumericLiteral",
// CHECK-NEXT:             "value": 1,
// CHECK-NEXT:             "raw": "1"
// CHECK-NEXT:           },
// CHECK-NEXT:           "computed": false
// CHECK-NEXT:         },
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "TSEnumMember",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "Identifier",
// CHECK-NEXT:             "name": "default"
// CHECK-NEXT:           },
// CHECK-NEXT:           "initializer": null,
// CHECK-NEXT:           "computed": false
// CHECK-NEXT:         },
// CHECK-NEXT:         {
// CHECK-NEXT:           "type": "TSEnumMember",
// CHECK-NEXT:           "id": {
// CHECK-NEXT:             "type": "StringLiteral",
// CHECK-NEXT:             "value": "c"
// CHECK-NEXT:           },
// CHECK-NEXT:           "initializer": null,
// CHECK-NEXT:           "computed": true
// CHECK-NEXT:         }
// CHECK-NEXT:       ],
// CHECK-NEXT:       "const": true
// CHECK-NEXT:     },
// CHECK-NEXT:     {
// CHECK-NEXT:       "type": "ExpressionStatement",
// CHECK-NEXT:       "expression": {
// CHECK-NEXT:         "type": "RegExpLiteral",
// CHECK-NEXT:         "pattern": "x",
// CHECK-NEXT:         "flags": ""
// CHECK-NEXT:       },
// CHECK-NEXT:       "directive": null
// CHECK-NEXT:     }

// CHECK-NEXT:   ]
// CHECK-NEXT: }
