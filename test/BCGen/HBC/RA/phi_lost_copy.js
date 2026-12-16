/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s

// The block testing `ch == '%'` writes `comment := true` into the register of
// the loop-header phi before its conditional branch. When the branch is not
// taken, the path continues to the back edge with `comment := comment`, which
// must still read the old value. The phi has to be copied even though it is
// only used inside the loop. Only the -O run forms that phi; the -O0 run is a
// baseline for the expected output.

function firstToken(s) {
  var comment = false;
  var i = 0;
  while (true) {
    var ch = s[i++];
    if (!ch) return 'EOF';
    if (comment) {
      if (ch == '\n') comment = false;
    } else if (ch == '%') {
      comment = true;
    } else if (ch != ' ') {
      return ch;
    }
  }
}

print(firstToken(' a'));
// CHECK: a
print(firstToken(' % b\n c'));
// CHECK-NEXT: c
