/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -g %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -Xes6-block-scoping=false %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// A finally block and the condition of a loop are compiled more than once, but
// the methods of an object literal in them only once. `super` in these must
// refer to the object of the copy that runs.

print("start");
// CHECK: start

function inFinally(how) {
  try {
    if (how === "return")
      return;
    if (how === "throw")
      throw 1;
  } finally {
    let proto = {x: how};
    let obj = {
      __proto__: proto,
      method() { return super.x; },
      get getter() { return super.x; },
      set setter(v) { super.x = v; print("setter", super.x, this.x); },
      *generator() { yield super.x; },
      async asyncMethod() { print("async", super.x); },
      ["comp" + "uted"]() { return (() => super.x)(); },
      nested: {
        __proto__: {x: "nested " + how},
        method() { return super.x; },
      },
    };
    obj.setter = 1;
    print(obj.method(), obj.getter, obj.generator().next().value);
    print(obj.computed(), "/", obj.nested.method());
    obj.asyncMethod();
  }
}

inFinally("return");
// CHECK-NEXT: setter return 1
// CHECK-NEXT: return return return
// CHECK-NEXT: return / nested return
// CHECK-NEXT: async return

inFinally("end");
// CHECK-NEXT: setter end 1
// CHECK-NEXT: end end end
// CHECK-NEXT: end / nested end
// CHECK-NEXT: async end

try {
  inFinally("throw");
} catch (e) {
  print("caught", e);
}
// CHECK-NEXT: setter throw 1
// CHECK-NEXT: throw throw throw
// CHECK-NEXT: throw / nested throw
// CHECK-NEXT: async throw
// CHECK-NEXT: caught 1

function inLoopConditions() {
  // In the second copy of the condition, `super` used to refer to the object
  // of the first one, so these loops didn't end.
  let i = 0;
  while ({__proto__: {x: i}, method() { return super.x < 2; }}.method()) {
    print("while", i);
    if (++i > 3)
      return;
  }
  for (i = 0; {__proto__: {x: i}, get getter() { return super.x < 2; }}.getter;
       ++i) {
    print("for", i);
    if (i > 3)
      return;
  }
  print("done");
}

inLoopConditions();
// CHECK-NEXT: while 0
// CHECK-NEXT: while 1
// CHECK-NEXT: for 0
// CHECK-NEXT: for 1
// CHECK-NEXT: done

// The methods can still be alive when the literal is evaluated again.
function keepObjects() {
  let printAll = (objects) => print(objects.map((o) => o.method()).join());
  let objects = [];
  let i = 0;
  while (objects.push({__proto__: {x: i}, method() { return super.x; }}) < 3)
    i++;
  printAll(objects);

  objects = [];
  for (i = 0; i < 3; i++)
    objects.push({__proto__: {x: i}, method() { return (() => super.x)(); }});
  printAll(objects);

  objects = [];
  for (i = 0; i < 3; i++) {
    try {
      if (i === 1)
        continue;
    } finally {
      objects.push({
        __proto__: {x: i},
        nested: {__proto__: {x: "nested " + i}, method() { return super.x; }},
        method() { return super.x + " " + this.nested.method(); },
      });
    }
  }
  printAll(objects);

  // This finally block isn't in a loop, but one of its copies is.
  function finallyAroundLoop(how) {
    try {
      if (how === 0)
        return;
      for (;;)
        if (how === 1)
          return;
        else
          break;
    } finally {
      objects.push({__proto__: {x: how}, method() { return super.x; }});
    }
  }
  objects = [];
  for (i = 0; i < 3; i++)
    finallyAroundLoop(i);
  printAll(objects);

  // Leave the finally block of a generator in each possible way.
  function* generator() {
    outer: for (let i = 0; ; i++) {
      try {
        yield i;
        if (i === 1)
          continue outer;
        if (i === 2)
          break outer;
      } finally {
        objects.push({__proto__: {x: i}, method() { return super.x; }});
      }
    }
  }
  objects = [];
  for (let value of generator()) {
  }
  for (let value of generator()) {
    if (value === 1)
      break;
  }
  printAll(objects);
}

keepObjects();
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: 0 nested 0,1 nested 1,2 nested 2
// CHECK-NEXT: 0,1,2
// CHECK-NEXT: 0,1,2,0,1
