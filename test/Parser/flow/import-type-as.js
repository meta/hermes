/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-flow -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// The imported type is called `as`.
import {type as} from 'm';
import {type as, x} from 'm';
// The name of the default import is `type`.
import type, {x} from 'm';

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ImportDeclaration",
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "type"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "attributes": [],
// CHECK-NEXT:      "importKind": "value"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ImportDeclaration",
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "attributes": [],
// CHECK-NEXT:      "importKind": "value"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ImportDeclaration",
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportDefaultSpecifier",
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "x"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "attributes": [],
// CHECK-NEXT:      "importKind": "value"
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
