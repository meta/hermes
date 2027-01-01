/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (printf 'async () => { await \001using a = b; }' | %hermesc -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'declare \001class A {}' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'declare /*\377*/ type \001A = B;' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'const \001enum A {}' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'namespace \001A {}' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'type A = () => asserts \001b;' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'a = match \001(b) {}' | %hermesc -parse-flow -Xparse-flow-match -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'async \001component A() {}' | %hermesc -parse-flow -Xparse-component-syntax -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'export default async \001hook useA() {}' | %hermesc -parse-flow -Xparse-component-syntax -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s
// RUN: (printf 'declare async \001hook useA(): void;' | %hermesc -parse-flow -Xparse-component-syntax -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s

// A lookahead skips the invalid character, and sees the token after it. At the
// error limit, the source ends there instead. This must not fail an assertion.
// CHECK: error: too many errors emitted
