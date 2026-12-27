/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// SuperCall and ImportCall are CallExpressions, not MemberExpressions, so they
// cannot be used directly as the callee of `new` (in plain JS, Flow, TS, and
// lazy pre-parsing).

// RUN: (! printf 'new super({}, {});\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-5 %s
// RUN: (! printf 'new super();\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-5 %s
// RUN: (! printf 'new new super();\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-9 %s
// RUN: (! printf 'new super(1).foo;\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-5 %s
// RUN: (! printf 'class B extends A { constructor() { new super(); } }\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-41 %s
// RUN: (! printf 'class C extends new super() {}\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-21 %s
// RUN: (! printf 'new super;\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-BARE %s
// RUN: (! printf 'new super`abc`;\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-BARE %s
// RUN: (! printf 'new super?.x;\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-BARE %s
// RUN: (! printf 'new super<T>();\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-BARE %s
// RUN: (! printf 'new super<T>();\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-BARE %s

// RUN: (! printf "new import('foo');\n" | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-5 %s
// RUN: (! printf "new new import('foo');\n" | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-9 %s
// RUN: (! printf "new import('foo', { with: { type: 'json' } }).then();\n" | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-5 %s
// RUN: (! printf 'new import;\n' | %hermesc -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-BARE %s

// Speculative parses under Flow and TypeScript must not swallow the errors.
// RUN: (! printf '1 ? new super(1) : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-9 %s
// RUN: (! printf '1 ? new super(1) : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-9 %s
// RUN: (! printf "1 ? new import('a') : 2;\n" | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-9 %s
// RUN: (! printf "1 ? new import('a') : 2;\n" | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-9 %s
// RUN: (! printf '1 ? { a() { new super(); } } : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-17 %s
// RUN: (! printf '1 ? { a() { new super(); } } : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-17 %s
// RUN: (! printf 'async (x = new super()) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-16 %s
// RUN: (! printf '1 ? async () => new super(1) : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-21 %s
// RUN: (! printf "1 ? async () => new import('a') : 2;\n" | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-21 %s
// RUN: (! printf '<T>(x) => { new super(); };\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=SUPER-17 %s
// RUN: (! printf "<T>(x) => { new import('a'); };\n" | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=IMPORT-17 %s
// RUN: (! printf '<T>(x) => { new a?.b(); };\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-CHAIN %s

// Uncalled lazy functions and speculative rollbacks with arrows must fail
// cleanly in preParseBuffer without asserting.
// RUN: (! printf 'function g() { return 1 ? new super(1) : 2; }\n' | %hermes -lazy - 2>&1) | %FileCheck --check-prefix=SUPER-31 %s
// RUN: (! printf 'function g() { return 1 ? new super(1) : 2; }\n' | %hermes -parse-flow -lazy - 2>&1) | %FileCheck --check-prefix=SUPER-31 %s
// RUN: (! printf 'function g() { return 1 ? new super(1) : 2; }\n' | %hermes -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=SUPER-31 %s
// RUN: (! printf "function g() { return 1 ? new import('a') : 2; }\n" | %hermes -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=IMPORT-31 %s
// RUN: (! printf '1 ? [() => 0, new super(1)] : 2;\n' | %hermes -parse-flow -lazy - 2>&1) | %FileCheck --check-prefix=SUPER-19 %s
// RUN: (! printf '1 ? [() => 0, new super(1)] : 2;\n' | %hermes -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=SUPER-19 %s
// RUN: (! printf "1 ? [() => 0, new import('a')] : 2;\n" | %hermes -parse-flow -lazy - 2>&1) | %FileCheck --check-prefix=IMPORT-19 %s
// RUN: (! printf "1 ? [() => 0, new import('a')] : 2;\n" | %hermes -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=IMPORT-19 %s

// SUPER-5: <stdin>:1:5: error: cannot use 'new' with 'super()'
// SUPER-9: <stdin>:1:9: error: cannot use 'new' with 'super()'
// SUPER-16: <stdin>:1:16: error: cannot use 'new' with 'super()'
// SUPER-17: <stdin>:1:17: error: cannot use 'new' with 'super()'
// SUPER-19: <stdin>:1:19: error: cannot use 'new' with 'super()'
// SUPER-21: <stdin>:1:21: error: cannot use 'new' with 'super()'
// SUPER-31: <stdin>:1:31: error: cannot use 'new' with 'super()'
// SUPER-41: <stdin>:1:41: error: cannot use 'new' with 'super()'
// SUPER-BARE: <stdin>:1:10: error: '[' or '.' expected after 'super' keyword

// IMPORT-5: <stdin>:1:5: error: cannot use 'new' with 'import()'
// IMPORT-9: <stdin>:1:9: error: cannot use 'new' with 'import()'
// IMPORT-17: <stdin>:1:17: error: cannot use 'new' with 'import()'
// IMPORT-19: <stdin>:1:19: error: cannot use 'new' with 'import()'
// IMPORT-21: <stdin>:1:21: error: cannot use 'new' with 'import()'
// IMPORT-31: <stdin>:1:31: error: cannot use 'new' with 'import()'
// IMPORT-BARE: <stdin>:1:11: error: '.' expected after 'import' keyword
// OPT-CHAIN: <stdin>:1:18: error: Constructor calls may not contain an optional chain
