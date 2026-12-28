/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -eager -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s
// RUN: %hermes -Od -Xdirect-force-fallback-generators -lazy -Xes6-block-scoping -Xenable-tdz %s | %FileCheck %s

// 1. Direct outer A (synthetic `this`, captured `let x`, `const y` TDZ,
//    `for (let i)` captured binding, uncaptured `z`) enclosing generator,
//    async, and ES6 class functions reading/mutating captures.
function outerA(init) {
  let x = init;
  let z = 999; // uncaptured local in Direct A

  // Read `const y` before initialization from fallback generator -> TDZ error.
  function* readYBeforeInit() {
    yield y;
  }
  let tdzCaught = false;
  try {
    readYBeforeInit().next();
  } catch (e) {
    tdzCaught = e instanceof ReferenceError;
  }

  const y = 7;

  // Fallback generator reading & mutating captured `x` and reading `const y`.
  function* genFn(step) {
    yield x + y;
    x += step;
    yield x;
    return x + y;
  }

  // Fallback async arrow capturing synthetic `this` + `x` + `y` across `await`.
  const asyncArrow = async (inc) => {
    const tag = this.tag;
    const before = x;
    await Promise.resolve();
    x += inc;
    return tag + ":" + before + "->" + x + ":" + y;
  };

  // Direct `for (let i)` capturing per-iteration `i` inside fallback generator
  // and fallback async closures.
  const genLoops = [];
  const asyncLoops = [];
  for (let i = 0; i < 3; ++i) {
    genLoops.push(function* () {
      yield i;
      i += 10;
      yield i;
    });
    asyncLoops.push(async () => {
      await Promise.resolve();
      return i;
    });
  }

  // Direct enclosing ES6 class reading/mutating `x`.
  function makeClassInst(delta) {
    class Box {
      constructor(v) {
        this.v = v;
      }
      bump() {
        x += delta;
        return this.v + x + y;
      }
    }
    return new Box(100);
  }

  const g = genFn(5);
  const g1 = g.next().value;
  const g2 = g.next().value;
  const g3 = g.next().value;

  const loopVals = [];
  for (let k = 0; k < genLoops.length; ++k) {
    const it = genLoops[k]();
    loopVals.push(it.next().value + "/" + it.next().value);
  }

  const box = makeClassInst(2);
  const boxVal = box.bump();

  return {
    tdzCaught: tdzCaught,
    gVals: [g1, g2, g3].join(","),
    loopVals: loopVals.join(","),
    boxVal: boxVal,
    xNow: x,
    zVal: z,
    asyncArrow: asyncArrow,
    asyncLoops: asyncLoops,
  };
}

const resA = outerA.call({ tag: "OBJ" }, 10);
print("tdz:", resA.tdzCaught);
// CHECK: tdz: true
print("gen:", resA.gVals);
// CHECK: gen: 17,15,22
print("for-let-gen:", resA.loopVals);
// CHECK: for-let-gen: 0/10,1/11,2/12
print("class-fallback:", resA.boxVal, resA.xNow, resA.zVal);
// CHECK: class-fallback: 124 17 999

// 2. Mixed Direct + IR-fallback tagged templates in the SAME BytecodeModule.
//    Direct site `tag\`a\`` and IR-fallback site `tag\`b\`` must receive
//    distinct template object IDs (shared externalTemplateIDCounter_).
function tag(strings) {
  return strings;
}
function directTemplateSite() {
  return tag`a`;
}
function* fallbackTemplateSite() {
  yield tag`b`;
}
const tmplDirect1 = directTemplateSite();
const tmplDirect2 = directTemplateSite();
const tmplFallback1 = fallbackTemplateSite().next().value;
const tmplFallback2 = fallbackTemplateSite().next().value;
print(
  "templates:",
  tmplDirect1 === tmplDirect2,
  tmplFallback1 === tmplFallback2,
  tmplDirect1 === tmplFallback1,
  tmplDirect1[0],
  tmplFallback1[0]
);
// CHECK: templates: true true false a b

// 3. Object method with `super.prop` in non-debug mode.
function makeSuperObj(extra) {
  const obj = {
    __proto__: { base: 40 },
    getVal() {
      return super.base + extra;
    },
  };
  return obj.getVal();
}
print("obj-super:", makeSuperObj(2));
// CHECK: obj-super: 42

// 4. Direct object method containing a nested arrow using `super` in
//    non-debug mode.
function makeNestedArrowSuperObj() {
  const obj = {
    __proto__: { x: 42 },
    m() {
      const a = () => super.x;
      return a();
    },
  };
  return obj.m();
}
print("nested-arrow-super:", makeNestedArrowSuperObj());
// CHECK: nested-arrow-super: 42

// 5. Object literal with `super`-using method inside a loop without captured
//    loop variable must get a fresh per-iteration homeObject slot.
function makeLoopSuperObjs() {
  const objs = [];
  for (let i = 0; i < 3; ++i) {
    objs.push({
      __proto__: { base: i * 10 },
      m() {
        return super.base;
      },
    });
  }
  return objs.map((o) => o.m()).join(",");
}
print("loop-super:", makeLoopSuperObjs());
// CHECK: loop-super: 0,10,20

// 6. Arrows (async arrow fallback and arrow containing class) referencing
//    enclosing Direct function's `arguments`.
function outerSyncArrowArgs(a, b) {
  const f = () => {
    class C {}
    return arguments[0] + arguments[1];
  };
  return f();
}
print("arrow-class-args:", outerSyncArrowArgs(10, 20));
// CHECK: arrow-class-args: 30

function outerAsyncArrowArgs(a, b) {
  const f = async () => arguments[0] + arguments[1];
  return f();
}

// Flush async arrow + for-let async captures + async arrow `arguments`.
Promise.all([
  resA.asyncArrow(3),
  resA.asyncLoops[0](),
  resA.asyncLoops[1](),
  resA.asyncLoops[2](),
  outerAsyncArrowArgs(10, 20),
]).then(function (vals) {
  print("async-bridge:", vals[0], vals[1], vals[2], vals[3], vals[4]);
});
// CHECK: async-bridge: OBJ:17->20:7 10 11 12 30
