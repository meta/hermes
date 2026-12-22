/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Od -eager -Xes6-block-scoping -Xenable-tdz -test262 %s 2>&1 | %FileCheck %s

// 1. const RHS-before-TDZ-before-TypeError ordering.
function testConstRhsBeforeTdzBeforeTypeError() {
  let log = [];
  const writeC = () => {
    c = (log.push("rhs"), 2);
  };
  try {
    writeC();
  } catch (e) {
    log.push(e.name);
  }
  const c = 1;
  try {
    writeC();
  } catch (e) {
    log.push(e.name);
  }
  return log.join(",");
}
print("constOrder:", testConstRhsBeforeTdzBeforeTypeError());

// 2. Straight-line Uninit TDZ emits DK_Warning in -test262 and throws
//    ReferenceError at runtime.
function testStraightLineTDZ() {
  let err = "none";
  try {
    print(uninitLet);
  } catch (e) {
    err = e.name;
  }
  let uninitLet = 42;
  return err + ":" + uninitLet;
}
print("straightLine:", testStraightLineTDZ());

// 3. Destructured catch parameter obeys TDZ (`catch ({ a = b, b })`).
function testCatchDestructuringTDZ() {
  let err = "none";
  try {
    try {
      throw { b: 10 };
    } catch ({ a = b, b }) {
      return a + b;
    }
  } catch (e) {
    err = e.name;
  }
  return err;
}
print("catchTDZ:", testCatchDestructuringTDZ());

// 4. Env-backed and local-register TDZ reads into user local registers must not
//    clobber the destination local register when ThrowIfEmpty throws (C1).
function testTdzPreservesDstLocal() {
  // 4a. Outer-function env-backed TDZ read.
  function outerEnv() {
    function read() {
      var dst = 7;
      try {
        dst = src;
      } catch (e) {
        return dst;
      }
    }
    var result = read();
    let src = 1;
    return result;
  }

  // 4b. Same-function env-backed MaybeInit TDZ read.
  function sameFuncEnv(k) {
    var dst = 9;
    let capture = () => src;
    switch (k) {
      case 0:
        let src = 2;
        return capture();
      case 1:
        try {
          dst = src;
        } catch (e) {
          return dst;
        }
    }
  }

  // 4c. Same-function local-register MaybeInit TDZ read.
  function sameFuncLocal(k) {
    var dst = 11;
    switch (k) {
      case 0:
        let localSrc = 3;
        return localSrc;
      case 1:
        try {
          dst = localSrc;
        } catch (e) {
          return dst;
        }
    }
  }

  return outerEnv() + ":" + sameFuncEnv(1) + ":" + sameFuncLocal(1);
}
print("tdzPreserveDst:", testTdzPreservesDstLocal());

// 5. Uninitialized `var` declarations are runtime no-ops and must not overwrite
// a TDZ-bearing parameter (or a hoisted function sharing its binding) with
// `undefined` (mjsunit/regress-v8-13459).
function testVarDoesNotClobberTDZParam() {
  function localRestFn(...x) {
    {
      var x;
    }
    function x() {}
    var t1 = typeof x;
    var x = 10;
    return t1 + ":" + x;
  }
  function localRestKeep(...x) {
    var x;
    return x.length;
  }
  function capturedRestFn(...x) {
    {
      var x;
    }
    let get = () => x;
    function x() {}
    return typeof get();
  }
  function letUninitTransitions() {
    let before;
    try {
      before = y;
    } catch (e) {
      before = e.name;
    }
    let y;
    return before + ":" + String(y);
  }
  return (
    localRestFn(0) +
    "," +
    localRestKeep(1, 2, 3) +
    "," +
    capturedRestFn(0) +
    "," +
    letUninitTransitions()
  );
}
print("varTdzParam:", testVarDoesNotClobberTDZParam());

// CHECK: warning: TDZ violation: reading from uninitialized variable 'uninitLet'
// CHECK: warning: TDZ violation: reading from uninitialized variable 'b'
// CHECK: constOrder: rhs,ReferenceError,rhs,TypeError
// CHECK: straightLine: ReferenceError:42
// CHECK: catchTDZ: ReferenceError
// CHECK: tdzPreserveDst: 7:9:11
// CHECK: varTdzParam: function:10,3,function,ReferenceError:undefined
