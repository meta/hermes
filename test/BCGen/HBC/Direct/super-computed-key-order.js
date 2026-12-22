/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -eager %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Xdirect-hbc=0 -O0 %s | %FileCheck --match-full-lines %s

// 1. Simple assignment evaluates RHS before ToPropertyKey(key) (ES2024 / IR).
(function testAssignOrder() {
  const log = [];
  const k = {
    toString() {
      log.push("key");
      return "x";
    },
  };
  class A {}
  class T extends A {
    m() {
      super[k] = (log.push("rhs"), 1);
    }
  }
  const t = new T();
  t.m();
  print("assign:", log.join(","), t.x);
})();
// CHECK: assign: rhs,key 1

// 2. Compound assignment converts key twice (once for Get, once for Put).
(function testCompoundOrder() {
  const log = [];
  const k = {
    toString() {
      log.push("key");
      return "x";
    },
  };
  const obj = {
    __proto__: {
      get x() {
        return 5;
      },
      set x(v) {
        log.push("set:" + v);
      },
    },
    m() {
      super[k] += 10;
    },
  };
  obj.m();
  print("compound:", log.join(","));
})();
// CHECK: compound: key,key,set:15

// 3. Key local is protected against mutation by RHS.
(function testKeyMutationSafety() {
  const obj = {
    __proto__: {},
    m() {
      let k = "a";
      super[k] = ((k = "other"), 99);
      return this.a + ":" + this.other + ":" + k;
    },
  };
  print("mut-safe:", obj.m());
})();
// CHECK: mut-safe: 99:undefined:other

// 4. Prototype swap inside key.toString() happens after LoadParentNoTraps.
(function testProtoSwapInToString() {
  const objLoad = {
    __proto__: { x: 1 },
    m() {
      const k = {
        toString() {
          Object.setPrototypeOf(objLoad, { x: 2 });
          return "x";
        },
      };
      return super[k];
    },
  };
  const objCall = {
    __proto__: {
      f() {
        return 1;
      },
    },
    m() {
      const k = {
        toString() {
          Object.setPrototypeOf(objCall, {
            f() {
              return 2;
            },
          });
          return "f";
        },
      };
      return super[k]();
    },
  };
  const objOptCall = {
    __proto__: {
      f() {
        return 1;
      },
    },
    m() {
      const k = {
        toString() {
          Object.setPrototypeOf(objOptCall, {
            f() {
              return 2;
            },
          });
          return "f";
        },
      };
      return super[k]?.();
    },
  };
  const log = [];
  const objCompound = {
    __proto__: {
      get x() {
        return 1;
      },
      set x(v) {
        log.push("old:" + v);
      },
    },
    m() {
      const k = {
        toString() {
          log.push("key");
          Object.setPrototypeOf(objCompound, {
            get x() {
              return 2;
            },
            set x(v) {
              log.push("new:" + v);
            },
          });
          return "x";
        },
      };
      super[k] += 10;
      return log.join(",");
    },
  };
  print(
    "proto-swap:",
    objLoad.m(),
    objCall.m(),
    objOptCall.m(),
    objCompound.m()
  );
})();
// CHECK: proto-swap: 1 1 1 key,key,old:11
