/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od %S/../../../hermes/new-super-and-import.js | %FileCheck --match-full-lines %S/../../../hermes/new-super-and-import.js
// RUN: %hermes -Od -lazy %S/../../../hermes/new-super-and-import.js | %FileCheck --match-full-lines %S/../../../hermes/new-super-and-import.js
// RUN: (! printf '1 ? new super(1) : 2;\n' | %hermes -Od -parse-flow - 2>&1) | %FileCheck --check-prefix=FLOW %s
// RUN: (! printf '1 ? async () => new super(1) : 2;\n' | %hermes -Od -parse-flow - 2>&1) | %FileCheck --check-prefix=ASYNC %s
// RUN: (! printf '1 ? new super(1) : 2;\n' | %hermes -Od -parse-ts - 2>&1) | %FileCheck --check-prefix=TS %s
// RUN: (! printf 'function g() { return 1 ? new super(1) : 2; }\n' | %hermes -Od -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=LAZY %s
// RUN: printf 'const f = <T>(x) => { return x; }; print(f(5));\n' | %hermes -Od -parse-flow -lazy - | %FileCheck --check-prefix=GEN-ARROW %s
// RUN: printf 'const f = async (x) => { return x; }; f(5).then(print);\n' | %hermes -Od -parse-flow -lazy - | %FileCheck --check-prefix=ASYNC-LAZY %s
// RUN: printf 'const f = async (x) => { return x; }; f(5).then(print);\n' | %hermes -O -parse-flow -lazy - | %FileCheck --check-prefix=ASYNC-LAZY %s

// FLOW: <stdin>:1:9: error: cannot use 'new' with 'super()'
// ASYNC: <stdin>:1:21: error: cannot use 'new' with 'super()'
// TS: <stdin>:1:9: error: cannot use 'new' with 'super()'
// LAZY: <stdin>:1:31: error: cannot use 'new' with 'super()'
// GEN-ARROW: 5
// ASYNC-LAZY: 5
