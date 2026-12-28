/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -dump-bytecode -target=HBC -Xes6-block-scoping %s | %FileCheck --match-full-lines %s

// The required literal in the regex bytecode header: an ASCII string every
// match consumes. The dump prints it after the start set, escaping '"' and
// '\'.

// re17 of Octane RegExp. The group before "\/Qngr( and the group after it
// end the runs; the run after the second group, )\/", is shorter.
print(/(^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\"/g);
// CHECK-LABEL: {{.*}}: /(^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\"/g
// CHECK-NEXT:    Header: marked: 2 loops: 2 flags: 2 constraints: 4
// CHECK-NEXT:    StartSet: 0x00-0x5b 0x5d-0x7f nonascii
// CHECK-NEXT:    RequiredLiteral: "\"\\/Qngr("
// CHECK-NEXT:    0000  BeginMarkedSubexpression: 0

// A literal inside a + loop: abc is longer than the runs x and y.
print(/x(?:abc)+y/);
// CHECK-LABEL: {{.*}}: /x(?:abc)+y/
// CHECK-NEXT:    Header: marked: 0 loops: 1 flags: 0 constraints: 4
// CHECK-NEXT:    StartSet: 0x78
// CHECK-NEXT:    RequiredLiteral: "abc"
// CHECK-NEXT:    0000  MatchChar8: 'x'

// An alternation whose alternatives all require foo.
print(/(?:[ab]foo|[cd]foo)x/);
// CHECK-LABEL: {{.*}}: /(?:[ab]foo|[cd]foo)x/
// CHECK-NEXT:    Header: marked: 0 loops: 0 flags: 0 constraints: 4
// CHECK-NEXT:    StartSet: 0x61-0x64
// CHECK-NEXT:    RequiredLiteral: "foo"
// CHECK-NEXT:    0000  Alternation: {{.*}}

// An alternation without a common literal.
print(/abc|abd/);
// CHECK-LABEL: {{.*}}: /abc|abd/
// CHECK-NEXT:    Header: marked: 0 loops: 0 flags: 0 constraints: 4
// CHECK-NEXT:    StartSet: 0x61
// CHECK-NEXT:    0000  Alternation: {{.*}}

// A back-reference ends the run: bcd is longer than a.
print(/(a)\1bcd/);
// CHECK-LABEL: {{.*}}: /(a)\1bcd/
// CHECK-NEXT:    Header: marked: 1 loops: 0 flags: 0 constraints: 4
// CHECK-NEXT:    StartSet: 0x61
// CHECK-NEXT:    RequiredLiteral: "bcd"
// CHECK-NEXT:    0000  BeginMarkedSubexpression: 0

// A case-insensitive regex has no literal.
print(/abc/i);
// CHECK-LABEL: {{.*}}: /abc/i
// CHECK-NEXT:    Header: marked: 0 loops: 0 flags: 1 constraints: 4
// CHECK-NEXT:    StartSet: 0x41 0x61
// CHECK-NEXT:    0000  MatchNCharICase8: 'ABC'

// Lookarounds contribute nothing.
print(/(?<=abc)\d(?=def)/);
// CHECK-LABEL: {{.*}}: /(?<=abc)\d(?=def)/
// CHECK-NEXT:    Header: marked: 0 loops: 0 flags: 0 constraints: 4
// CHECK-NEXT:    StartSet: 0x30-0x39
// CHECK-NEXT:    0000  Lookaround: {{.*}}

// A loop that may run zero times contributes nothing.
print(/x*/);
// CHECK-LABEL: {{.*}}: /x*/
// CHECK-NEXT:    Header: marked: 0 loops: 1 flags: 0 constraints: 0
// CHECK-NEXT:    0000  Width1Loop: 0 greedy {0, 4294967295}
