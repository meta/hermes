/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hdb --Xes6-block-scoping %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping --lazy %s < %s.debug | %FileCheck --match-full-lines %s
// RUN: %hdb --Xes6-block-scoping -Od %s < %s.debug | %FileCheck --match-full-lines %s
// REQUIRES: debugger

// Loops that declare no variables also have a scope for each iteration, if the
// body has a closure. Look at the variables of the function from the head of the
// loop, and from bodies that aren't blocks.

function pause(value) {
  debugger;
  return value;
}

function whileLoop(param) {
  let n = 0;
  while (pause(n) < 1)
    pause(), (() => n)(), n++;
  while (n++ < 2)
    if (pause(true)) {
      let inner = 5;
      pause(inner);
      (() => n + inner)();
    }
  while (n++ < 4)
    for (let i = 7; i < 8; i++) {
      pause();
      (() => i)();
    }
}

function doWhileLoop(param) {
  let n = 0;
  do
    pause(), (() => n)();
  while (pause(n++) < 1);
}

function forLoop(param) {
  let n = 0;
  for (var i = 7; pause(i) < 8; i++)
    pause(), (() => i)();
  for (n = pause(1); n < 2; pause(n++)) {
    (() => n)();
  }
}

function* generator(param) {
  let n = 0;
  while (n++ < 2)
    yield (pause(), () => n);
}

whileLoop("while");
doWhileLoop("do");
forLoop("for");
for (let f of generator("generator")) {
}

// CHECK: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 2 5
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: while 4 7
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: do 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: do 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: do 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: do 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: for 0 7
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: for 0 7
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: for 0 8
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: for 0
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: for 2
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: generator 1
// CHECK-NEXT: Continuing execution
// CHECK-NEXT: Break on 'debugger' statement in pause: {{.*}}
// CHECK-NEXT: Selected frame 1
// CHECK-NEXT: generator 2
// CHECK-NEXT: Continuing execution
