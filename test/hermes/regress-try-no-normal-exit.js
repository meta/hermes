/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -O -exec %s | %FileCheck --match-full-lines %s

// The body of the try ends only by an exception. A value that is needed after
// the catch must stay live in the body. The register allocators used to give its
// register to another value.

let count = 0;
let thrown = 0;
function g(x) {
  if (++count > 5) {
    count = 0;
    throw ++thrown > 3 ? 2000 : x;
  }
}

function loop(g, a, o) {
  let v = a * 2;
  while (true) {
    o.x = v;
    o.y = o.y + ',' + v;
    try {
      let i = v;
      for (;;) {
        i = i + 1;
        g(i);
      }
    } catch (e) {
      if (e > 1000) return;
    }
  }
}
const o = {x: 0, y: ''};
loop(g, 10, o);
print(o.y);
// CHECK: ,20,20,20,20

// The same, with the value needed only by the outer handler.
function nested(g, a, o) {
  let v = a * 2;
  while (true) {
    o.y = o.y + ',' + v;
    try {
      try {
        let i = v;
        for (;;) {
          i = i + 1;
          g(i);
        }
      } finally {
        o.x = 1;
      }
    } catch (e) {
      if (e > 1000) return;
    }
  }
}
count = thrown = 0;
o.y = '';
nested(g, 10, o);
print(o.y);
// CHECK-NEXT: ,20,20,20,20
