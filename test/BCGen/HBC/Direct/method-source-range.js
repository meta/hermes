/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xg3 -Xhermes-internal-test-methods %S/../method-source-range.js | %FileCheck --check-prefix=CHKEAGER %S/../method-source-range.js
// RUN: %hermes -Od -lazy -Xg3 -Xhermes-internal-test-methods %S/../method-source-range.js | %FileCheck --check-prefix=CHKLAZY %S/../method-source-range.js
