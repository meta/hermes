/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermesc -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -O0 -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %hermes -O -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %hermes -Od -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %hermes -lazy -Xes6-block-scoping=false %s | %FileCheck --match-full-lines --check-prefix=OFF %s
// RUN: %shermes -O -Xes6-block-scoping=false -exec %s | %FileCheck --match-full-lines --check-prefix=OFF %s

// By default, each iteration of a loop has its own variables.

function show(name, fs) {
  print(name, fs.map(f => f()).join());
}

(function () {
  let fs = [];
  for (let i = 0; i < 3; i++) fs.push(() => i);
  show("for", fs);
// CHECK:for 0,1,2
// OFF:for 3,3,3

  // The update runs in the scope of the next iteration.
  fs = [];
  for (let i = 0; i < 3; fs.push(() => i), i++) {}
  show("update", fs);
// CHECK-NEXT:update 1,2,3
// OFF-NEXT:update 3,3,3

  fs = [];
  for (const x of ["a", "b"]) fs.push(() => x);
  show("for-of", fs);
// CHECK-NEXT:for-of a,b
// OFF-NEXT:for-of b,b

  fs = [];
  for (const x in { a: 1, b: 2 }) fs.push(() => x);
  show("for-in", fs);
// CHECK-NEXT:for-in a,b
// OFF-NEXT:for-in b,b

  fs = [];
  let n = 0;
  while (n < 3) {
    const c = n++;
    fs.push(() => c);
  }
  show("while", fs);
// CHECK-NEXT:while 0,1,2
// OFF-NEXT:while 2,2,2

  fs = [];
  n = 0;
  do {
    class C {
      static id = n;
    }
    fs.push(() => C.id);
  } while (++n < 3);
  show("do-while", fs);
// CHECK-NEXT:do-while 0,1,2
// OFF-NEXT:do-while 2,2,2

  fs = [];
  for (var v = 0; v < 3; v++) fs.push(() => v);
  show("var", fs);
// CHECK-NEXT:var 3,3,3
// OFF-NEXT:var 3,3,3
})();
