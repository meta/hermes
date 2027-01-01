/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: (! %hermesc -dump-ast %s 2>&1) | %FileCheck %s --match-full-lines
// RUN: (! printf '"use strict"; "\\8"' | %hermesc -dump-ast -ferror-limit=1 - 2>&1) | %FileCheck %s --check-prefix=LIMIT
// RUN: (! printf '"use strict"; "\\09"' | %hermesc -dump-ast -ferror-limit=1 - 2>&1) | %FileCheck %s --check-prefix=LIMIT

// LIMIT: :1:16: error: octal escapes, '\8' and '\9' are not allowed in strict mode
// LIMIT: error: too many errors emitted

// These are valid in loose code.
"\1 \8";

function f() {
  'a \07';
  'use strict';
// CHECK: {{.*}}:[[@LINE-2]]:6: error: octal escapes, '\8' and '\9' are not allowed in strict mode
// CHECK-NEXT:   'a \07';
// CHECK-NEXT:      ^

  '\0';
  '\8';
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:4: error: octal escapes, '\8' and '\9' are not allowed in strict mode
// CHECK-NEXT:   '\8';
// CHECK-NEXT:    ^
  '\09';
// CHECK-NEXT: {{.*}}:[[@LINE-1]]:4: error: octal escapes, '\8' and '\9' are not allowed in strict mode
// CHECK-NEXT:   '\09';
// CHECK-NEXT:    ^
}
// CHECK-NEXT: Emitted 3 errors. exiting.
