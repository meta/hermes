/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -parse-jsx -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! %hermesc -parse-ts -parse-jsx -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: %hermesc -parse-flow -parse-jsx -dump-ast -pretty=0 %s | %FileCheck %s --check-prefix=FLOW
// RUN: (echo '<a>b > c > d</a>' | %hermesc -parse-jsx -ferror-limit=1 -dump-ast - 2>&1; test $? = 2) | %FileCheck %s --check-prefix=LIMIT

// LIMIT: error: too many errors emitted
// `>` and `}` can't be a part of a text, but Flow accepts most of them.

<a>b > c</a>;
// CHECK: {{.*}}:[[@LINE-1]]:6: error: unexpected '>' in the text of a JSX element, use {'>'} instead
// FLOW: {"type":"JSXText","value":"b > c","raw":"b > c"}
<>{b} c }</>;
// CHECK: {{.*}}:[[@LINE-1]]:9: error: unexpected '}' in the text of a JSX element, use {'}'} instead
// FLOW-SAME: {"type":"JSXText","value":" c }","raw":" c }"}
<a b=">}">&gt;&rbrace;{'>'}</a>;
// CHECK: Emitted 2 errors. exiting.
