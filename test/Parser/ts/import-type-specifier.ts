/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermesc -parse-ts -dump-ast -pretty-json %s | %FileCheckOrRegen %s --match-full-lines

// `type` before a name in an import specifier is a modifier, unless it is the
// name itself.
import {type a, b, type default as c} from 'm';
import {type as d, type as as e, type type as f} from 'm';
import {type, type as} from 'm';
import {type as as} from 'm';
import type {type} from 'm';
// The name of the default import is `type`, and `from` in the last one.
import type, {type g} from 'm';
import type, * as h from 'm';
import type from from 'm';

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
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "a"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "b"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "default"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "c"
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
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "d"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "e"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "type"
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "f"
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
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        },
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
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "as"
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
// CHECK-NEXT:          "type": "ImportSpecifier",
// CHECK-NEXT:          "imported": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          },
// CHECK-NEXT:          "importKind": "value"
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "attributes": [],
// CHECK-NEXT:      "importKind": "type"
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
// CHECK-NEXT:            "name": "g"
// CHECK-NEXT:          },
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "g"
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
// CHECK-NEXT:          "type": "ImportDefaultSpecifier",
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "type"
// CHECK-NEXT:          }
// CHECK-NEXT:        },
// CHECK-NEXT:        {
// CHECK-NEXT:          "type": "ImportNamespaceSpecifier",
// CHECK-NEXT:          "local": {
// CHECK-NEXT:            "type": "Identifier",
// CHECK-NEXT:            "name": "h"
// CHECK-NEXT:          }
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
// CHECK-NEXT:            "name": "from"
// CHECK-NEXT:          }
// CHECK-NEXT:        }
// CHECK-NEXT:      ],
// CHECK-NEXT:      "source": {
// CHECK-NEXT:        "type": "StringLiteral",
// CHECK-NEXT:        "value": "m"
// CHECK-NEXT:      },
// CHECK-NEXT:      "attributes": [],
// CHECK-NEXT:      "importKind": "type"
// CHECK-NEXT:    }
// CHECK-NEXT:  ]
// CHECK-NEXT:}
