/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -fno-std-globals -typed -parse-ts -dump-transpiled-ast -pretty -script %s | %FileCheckOrRegen %s --match-full-lines

type Points = [[number, number], string[]];
type Empty = [];

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TypeAlias",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "Points"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "right": {
// CHECK-NEXT:        "type": "TupleTypeAnnotation",
// CHECK-NEXT:        "elementTypes": [
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "TupleTypeAnnotation",
// CHECK-NEXT:            "elementTypes": [
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "NumberTypeAnnotation"
// CHECK-NEXT:              },
// CHECK-NEXT:              {
// CHECK-NEXT:                "type": "NumberTypeAnnotation"
// CHECK-NEXT:              }
// CHECK-NEXT:            ],
// CHECK-NEXT:            "inexact": false
// CHECK-NEXT:          },
// CHECK-NEXT:          {
// CHECK-NEXT:            "type": "ArrayTypeAnnotation",
// CHECK-NEXT:            "elementType": {
// CHECK-NEXT:              "type": "StringTypeAnnotation"
// CHECK-NEXT:            }
// CHECK-NEXT:          }
// CHECK-NEXT:        ],
// CHECK-NEXT:        "inexact": false
// CHECK-NEXT:      }
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "TypeAlias",
// CHECK-NEXT:      "id": {
// CHECK-NEXT:        "type": "Identifier",
// CHECK-NEXT:        "name": "Empty"
// CHECK-NEXT:      },
// CHECK-NEXT:      "typeParameters": null,
// CHECK-NEXT:      "right": {
// CHECK-NEXT:        "type": "TupleTypeAnnotation",
// CHECK-NEXT:        "elementTypes": [],
// CHECK-NEXT:        "inexact": false
// CHECK-NEXT:      }
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
