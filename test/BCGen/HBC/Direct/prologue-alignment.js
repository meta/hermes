/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -Xdirect-hbc -O0 -eager -dump-bytecode -pretty=0 %s | %FileCheck --check-prefix=CHKBC %s
// RUN: %hermes -Xdirect-hbc -O0 -eager %s | %FileCheck --check-prefix=CHKOUT %s

// 1. Three functions with P % 4 == 1 (P = 5), P % 4 == 2 (P = 2), and
//    P % 4 == 3 (P = 3), each containing:
//    - a 12-case UIntSwitchImm (with duplicate cases),
//    - a 12-case StringSwitchImm (with duplicate cases), AND
//    - a try/catch that throws across the shifted handler boundary.

function alignMod1(u, s, shouldThrow) {
  // Repeat 0 (2B LoadConstZero) and 7 (3B LoadConstUInt8) => P = 5 (5 % 4 == 1).
  var pad = (u + 0) + (u + 0) + (u + 7) + (u + 7);
  var ur = -1;
  switch (u) {
    case 0: ur = 100; break;
    case 1: ur = 101; break;
    case 2: ur = 102; break;
    case 3: ur = 103; break;
    case 3: ur = 999; break;
    case 4: ur = 104; break;
    case 5: ur = 105; break;
    case 6: ur = 106; break;
    case 7: ur = 107; break;
    case 8: ur = 108; break;
    case 9: ur = 109; break;
    case 10: ur = 110; break;
    case 11: ur = 111; break;
    default: ur = 199; break;
  }
  var sr = "none";
  switch (s) {
    case "k0": sr = "v0"; break;
    case "k1": sr = "v1"; break;
    case "k2": sr = "v2"; break;
    case "k3": sr = "v3"; break;
    case "k4": sr = "v4"; break;
    case "k4": sr = "DUP"; break;
    case "k5": sr = "v5"; break;
    case "k6": sr = "v6"; break;
    case "k7": sr = "v7"; break;
    case "k8": sr = "v8"; break;
    case "k9": sr = "v9"; break;
    case "k10": sr = "v10"; break;
    case "k11": sr = "v11"; break;
    default: sr = "vdef"; break;
  }
  var caught = "ok";
  try {
    if (shouldThrow) {
      throw "err1";
    }
  } catch (e) {
    caught = e;
  }
  return pad + ":" + ur + ":" + sr + ":" + caught;
}

function alignMod2(u, s, shouldThrow) {
  // Repeat 0 (2B LoadConstZero) => P = 2 (2 % 4 == 2).
  var pad = (u + 0) + (u + 0);
  var ur = -1;
  switch (u) {
    case 0: ur = 200; break;
    case 1: ur = 201; break;
    case 2: ur = 202; break;
    case 3: ur = 203; break;
    case 4: ur = 204; break;
    case 5: ur = 205; break;
    case 5: ur = 888; break;
    case 6: ur = 206; break;
    case 7: ur = 207; break;
    case 8: ur = 208; break;
    case 9: ur = 209; break;
    case 10: ur = 210; break;
    case 11: ur = 211; break;
    default: ur = 299; break;
  }
  var sr = "none";
  switch (s) {
    case "m0": sr = "w0"; break;
    case "m1": sr = "w1"; break;
    case "m2": sr = "w2"; break;
    case "m3": sr = "w3"; break;
    case "m4": sr = "w4"; break;
    case "m5": sr = "w5"; break;
    case "m6": sr = "w6"; break;
    case "m6": sr = "DUP"; break;
    case "m7": sr = "w7"; break;
    case "m8": sr = "w8"; break;
    case "m9": sr = "w9"; break;
    case "m10": sr = "w10"; break;
    case "m11": sr = "w11"; break;
    default: sr = "wdef"; break;
  }
  var caught = "ok";
  try {
    if (shouldThrow) {
      throw "err2";
    }
  } catch (e) {
    caught = e;
  }
  return pad + ":" + ur + ":" + sr + ":" + caught;
}

function alignMod3(u, s, shouldThrow) {
  // Repeat 7 (3B LoadConstUInt8) => P = 3 (3 % 4 == 3).
  var pad = (u + 7) + (u + 7);
  var ur = -1;
  switch (u) {
    case 0: ur = 300; break;
    case 1: ur = 301; break;
    case 2: ur = 302; break;
    case 3: ur = 303; break;
    case 4: ur = 304; break;
    case 5: ur = 305; break;
    case 6: ur = 306; break;
    case 7: ur = 307; break;
    case 7: ur = 777; break;
    case 8: ur = 308; break;
    case 9: ur = 309; break;
    case 10: ur = 310; break;
    case 11: ur = 311; break;
    default: ur = 399; break;
  }
  var sr = "none";
  switch (s) {
    case "n0": sr = "x0"; break;
    case "n1": sr = "x1"; break;
    case "n2": sr = "x2"; break;
    case "n3": sr = "x3"; break;
    case "n4": sr = "x4"; break;
    case "n5": sr = "x5"; break;
    case "n6": sr = "x6"; break;
    case "n7": sr = "x7"; break;
    case "n8": sr = "x8"; break;
    case "n8": sr = "DUP"; break;
    case "n9": sr = "x9"; break;
    case "n10": sr = "x10"; break;
    case "n11": sr = "x11"; break;
    default: sr = "xdef"; break;
  }
  var caught = "ok";
  try {
    if (shouldThrow) {
      throw "err3";
    }
  } catch (e) {
    caught = e;
  }
  return pad + ":" + ur + ":" + sr + ":" + caught;
}

print(
  "mod1:",
  alignMod1(3, "k4", true),
  alignMod1(11, "k11", false),
  alignMod1(99, "miss", false)
);
// CHKOUT: mod1: 26:103:v4:err1 58:111:v11:ok 410:199:vdef:ok

print(
  "mod2:",
  alignMod2(5, "m6", true),
  alignMod2(0, "m10", false),
  alignMod2(99, "miss", false)
);
// CHKOUT: mod2: 10:205:w6:err2 0:200:w10:ok 198:299:wdef:ok

print(
  "mod3:",
  alignMod3(7, "n8", true),
  alignMod3(10, "n0", false),
  alignMod3(99, "miss", false)
);
// CHKOUT: mod3: 28:307:x8:err3 34:310:x0:ok 212:399:xdef:ok

// CHKBC: Function<alignMod1>(4 params,
// CHKBC-NEXT: Offset in debug table: source {{.*}}
// CHKBC-NEXT: [@ 0] LoadConstZero
// CHKBC-NEXT: [@ 2] LoadConstUInt8 {{[0-9]+}}<Reg8>, 7<UInt8>
// CHKBC-NEXT: [@ 5] LoadParam 0<Reg8>, 1<UInt8>
// CHKBC: UIntSwitchImm
// CHKBC: StringSwitchImm
// CHKBC: Exception Handlers:

// CHKBC: Function<alignMod2>(4 params,
// CHKBC-NEXT: Offset in debug table: source {{.*}}
// CHKBC-NEXT: [@ 0] LoadConstZero
// CHKBC-NEXT: [@ 2] LoadParam 0<Reg8>, 1<UInt8>
// CHKBC: UIntSwitchImm
// CHKBC: StringSwitchImm
// CHKBC: Exception Handlers:

// CHKBC: Function<alignMod3>(4 params,
// CHKBC-NEXT: Offset in debug table: source {{.*}}
// CHKBC-NEXT: [@ 0] LoadConstUInt8 {{[0-9]+}}<Reg8>, 7<UInt8>
// CHKBC-NEXT: [@ 3] LoadParam 0<Reg8>, 1<UInt8>
// CHKBC: UIntSwitchImm
// CHKBC: StringSwitchImm
// CHKBC: Exception Handlers:

// 2. Both +0.0 and -0.0 used inside a loop: BOTH LoadConstZero and
//    LoadConstDouble -0 must appear inside [0, P) in distinct prologue
//    registers feeding uses inside the loop, with exact runtime +/-Infinity.
function identity(v) {
  return v;
}

function signedZeroLoop(n, fn) {
  var pos = 1;
  var neg = 1;
  var i = 0;
  while (i < n) {
    pos = fn(0.0);
    neg = fn(-0.0);
    i++;
  }
  return (1 / pos === Infinity) + ":" + (1 / neg === -Infinity);
}
print("signedZeroLoop:", signedZeroLoop(3, identity));
// CHKOUT: signedZeroLoop: true:true

// CHKBC: Function<signedZeroLoop>(3 params,
// CHKBC: [@ {{[0-9]+}}] LoadConstZero [[POSZ:[0-9]+]]<Reg8>
// CHKBC: [@ {{[0-9]+}}] LoadConstDouble [[NEGZ:[0-9]+]]<Reg8>, -0.000000e+00<Double>
// CHKBC: [@ {{[0-9]+}}] LoadParam 0<Reg8>, 1<UInt8>
// CHKBC: JNotLessLong
// CHKBC: Call2 {{[0-9]+}}<Reg8>, {{[0-9]+}}<Reg8>, {{[0-9]+}}<Reg8>, [[POSZ]]<Reg8>
// CHKBC: Call2 {{[0-9]+}}<Reg8>, {{[0-9]+}}<Reg8>, {{[0-9]+}}<Reg8>, [[NEGZ]]<Reg8>

// 3. String literal inside a loop: numeric constant is hoisted into [0, P),
//    while LoadConstString MUST stay AFTER [0, P) inside the loop body.
function stringInLoop(n) {
  var acc = "";
  var i = 0;
  while (i < n) {
    acc = acc + "loop_str";
    i = i + 1;
  }
  return acc;
}
print("stringInLoop:", stringInLoop(3));
// CHKOUT: stringInLoop: loop_strloop_strloop_str

// CHKBC: Function<stringInLoop>(2 params,
// CHKBC-NEXT: Offset in debug table: source {{.*}}
// CHKBC-NEXT: [@ 0] LoadConstUInt8 [[ONE:[0-9]+]]<Reg8>, 1<UInt8>
// CHKBC-NOT: LoadConstString
// CHKBC-NEXT: [@ 3] LoadParam 0<Reg8>, 1<UInt8>
// CHKBC: JNotLessLong
// CHKBC: LoadConstString
// CHKBC: Add {{[0-9]+}}<Reg8>, {{[0-9]+}}<Reg8>, [[ONE]]<Reg8>
