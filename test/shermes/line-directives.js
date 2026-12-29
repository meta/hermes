/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -O -g1 -Xline-directives -emit-c %s -o %t.c && %FileCheck --match-full-lines %s < %t.c
// RUN: %shermes -O -g1 -Xline-directives -emit-c %s -o %t.c && %python -c 'import sys; L = open(sys.argv[1]).read().split("\n"); print([int(s.split()[1]) - n for n, s in enumerate(L, 1) if s.startswith("#line") and s.endswith(".c\"")])' %t.c | %FileCheck --match-full-lines --check-prefix=NUM %s

// The lines of a function body name the JavaScript file. After the function, a
// line directive must switch back to the C file, or the C compiler keeps
// counting from the last line of JavaScript.

function f(x) {
  return x.y;
}
print(f({y: 1}));

// CHECK:   return {{.*}};
// CHECK-NEXT: #line 18 "{{.*}}line-directives.js"
// CHECK-NEXT: }
// CHECK-NEXT: #line {{[0-9]+}} "{{.*}}.c"
// CHECK:   return {{.*}};
// CHECK-NEXT: #line 16 "{{.*}}line-directives.js"
// CHECK-NEXT: }
// CHECK-NEXT: #line {{[0-9]+}} "{{.*}}.c"
// CHECK-NOT: #line {{.*}}

// The directive names the line after it.
// NUM: [1, 1]
