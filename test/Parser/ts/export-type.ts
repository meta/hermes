/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// Exports of types, with `type` before a name or before the whole clause.
export {type a, b, type b as c};
export {type as d, type as as e, type default} from 'm';
export {type, type as, type as as};
export type {a, b as f};
export type
{default} from 'm';
export type * from 'm';
export type * as g from 'm';
export type T = number;

// Auto-generated content below. Please do not modify manually.

// CHECK:{
// CHECK-NEXT:  "type": "Program",
// CHECK-NEXT:  "body": [
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "c"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "type"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": null,
// CHECK-NEXT:      "exportKind": "value"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "d"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "e"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "default"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "default"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "type"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "exportKind": "value"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": null,
// CHECK-NEXT:      "exportKind": "value"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "f"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": null,
// CHECK-NEXT:      "exportKind": "type"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "default"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "default"
// CHECK-NEXT:          },
// CHECK-NEXT:          "exportKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "exportKind": "type"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportAllDeclaration",
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "exportKind": "type"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": null,
// CHECK-NEXT:      "specifiers": [
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ExportNamespaceSpecifier",
// CHECK-NEXT:          "exported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "g"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "exportKind": "type"
// CHECK-NEXT:    },
// CHECK-NEXT:    {
// CHECK-NEXT:      "type": "ExportNamedDeclaration",
// CHECK-NEXT:      "declaration": {
// CHECK-NEXT:        "type": "TSTypeAliasDeclaration",
// CHECK-NEXT:        "id": {
// CHECK-NEXT:          "type": "Identifier",
// CHECK-NEXT:          "name": "T"
// CHECK-NEXT:        },
// CHECK-NEXT:        "typeParameters": null,
// CHECK-NEXT:        "typeAnnotation": {
// CHECK-NEXT:          "type": "TSNumberKeyword"
// CHECK-NEXT:        }
// CHECK-NEXT:      },
// CHECK-NEXT:      "specifiers": [],
// CHECK-NEXT:      "source": null,
// CHECK-NEXT:      "exportKind": "value"
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
