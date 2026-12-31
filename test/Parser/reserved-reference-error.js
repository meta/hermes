/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! printf 'function* g() { x = {yield}; }' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=YIELD
// RUN: (! printf '"use strict"; x = let + 1;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=LET
// RUN: (! printf '"use strict"; x = let => 1;' | %hermesc -dump-ast - 2>&1) | %FileCheck %s --check-prefix=ARROW

// YIELD: :1:22: error: Unexpected usage of 'yield' as an identifier reference
// LET: :1:19: error: Unexpected usage of 'let' as an identifier reference
// There is only one error.
// ARROW: Emitted 1 errors
