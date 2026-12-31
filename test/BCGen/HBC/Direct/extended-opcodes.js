/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %S/../extended-opcodes.js | %FileCheck --match-full-lines %S/../extended-opcodes.js
// RUN: %hermes -Od -target=HBC -dump-bytecode %S/../extended-opcodes.js | %FileCheck --check-prefix=CHKBC %S/../extended-opcodes.js

// Every instruction in the second level of opcodes, with DirectBCGen.
