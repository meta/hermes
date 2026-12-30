/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf "import type from, {x} from 'm';" | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --match-full-lines %s
// RUN: (! printf "import type from, {x} from 'm';" | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --match-full-lines %s

// `type` is the name of the default import here, and not `from`.
// CHECK: <stdin>:1:17: error: 'string' expected after 'from'
