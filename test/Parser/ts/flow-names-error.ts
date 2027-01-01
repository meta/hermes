/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'type A = B@c;' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=AT
// RUN: (! printf 'type A = {@@iterator: B};' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=KEY
// RUN: (! echo 'type A = {%%checks: B};' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck %s --check-prefix=KEY
// RUN: printf 'type A = B@c;' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck %s --check-prefix=FLOW

// Only Flow has these names.
// AT: :1:11: error: ';' expected
// KEY: :1:11: error: invalid property name
// FLOW: "name":"B@c"
