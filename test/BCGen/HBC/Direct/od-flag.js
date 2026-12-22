/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// 1. Default `hermes` stays on IR `-O` eager (`Full opts` + `HBC Lowering`),
//    and `-O`, `-O0`, `-Og`, `-lazy` all stay on IR.
// RUN: %hermes -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKIR_OPT %s
// RUN: %hermes -O -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKIR_OPT %s
// RUN: %hermes -O0 -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKIR %s
// RUN: %hermes -Og -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKIR %s
// RUN: %hermes -lazy -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKIR %s

// 2. `-Od` explicitly selects Direct AST-to-HBC (smart-lazy by default, zero
//    IR pass-manager tables in `-ftime-report`), and works with `-eager`,
//    `-lazy`, `-Xg3`, `-dump-bytecode`, and `hermesc -Od -emit-binary`.
// RUN: %hermes -Od -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT %s
// RUN: %hermes -Od -eager -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT %s
// RUN: %hermes -Od -lazy -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT %s
// RUN: %hermes -Od -Xg3 -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT %s
// RUN: %hermes -Od -dump-bytecode -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT_DUMP %s
// RUN: %hermesc -dump-bytecode -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKHERMESC_IR %s
// RUN: %hermesc -Od -dump-bytecode -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKDIRECT_DUMP %s
// RUN: %hermesc -Od -emit-binary -out %t.od.hbc %s && %hermes -Xhermes-internal-test-methods %t.od.hbc | %FileCheck --check-prefix=CHKEVAL %s

// 3. Default `-Xg3`, `-O -Xg3`, and `-O4 -Xg3` remain rejected;
//    `-Od -Xcustom-opt` and conflicting `-Od -O` are rejected cleanly.
// RUN: (! %hermes -Xg3 -Xhermes-internal-test-methods %s > %t.g3_def.err 2>&1) && %FileCheck --check-prefix=CHKG3ERR %s < %t.g3_def.err
// RUN: (! %hermes -O -Xg3 -Xhermes-internal-test-methods %s > %t.g3_o.err 2>&1) && %FileCheck --check-prefix=CHKG3ERR %s < %t.g3_o.err
// RUN: (! %hermes -O4 -Xg3 -Xhermes-internal-test-methods %s > %t.g3_o4.err 2>&1) && %FileCheck --check-prefix=CHKG3ERR %s < %t.g3_o4.err
// RUN: (! %hermes -Od -Xcustom-opt=simplestackpromotion -Xhermes-internal-test-methods %s > %t.od_custom.err 2>&1) && %FileCheck --check-prefix=CHKODCUSTOMERR %s < %t.od_custom.err
// RUN: (! %hermes -Od -O -Xhermes-internal-test-methods %s > %t.od_o.err 2>&1) && %FileCheck --check-prefix=CHKODOERR %s < %t.od_o.err

// 4. `-Od -basic-block-profiling` falls back cleanly to unoptimized IR.
// RUN: %hermes -Od -basic-block-profiling -Xhermes-internal-test-methods -ftime-report %s 2>&1 | %FileCheck --check-prefix=CHKOD_IR_FALLBACK %s

// 5. `-Od -parse-flow` fallback regressions: a >160-byte function `big()` +
//    top-level Flow TypeCastExpression `(big(): any)` falls back cleanly to
//    unoptimized IR (no `Full opts`) under `-Od -parse-flow -lazy`, padded
//    >64 KiB smart-lazy `-Od -parse-flow`, eager `-Od -Xg3 -eager -parse-flow`,
//    and `-Od -Xg3 -dump-bytecode -parse-flow`.
// RUN: printf 'function big() {\n  var pad = "%0200d";\n  return pad.length;\n}\n' 0 > %t.flow_small.js
// RUN: printf 'var y = (big(): any);\nprint("flow-lazy:", y);\n' >> %t.flow_small.js
// RUN: printf '// %070000d\n' 0 > %t.flow_large.js
// RUN: cat %t.flow_small.js >> %t.flow_large.js
// RUN: %hermes -Od -parse-flow -lazy -ftime-report %t.flow_small.js 2>&1 | %FileCheck --check-prefix=CHKFLOW %s
// RUN: %hermes -Od -parse-flow -ftime-report %t.flow_large.js 2>&1 | %FileCheck --check-prefix=CHKFLOW %s
// RUN: %hermes -Od -Xg3 -eager -parse-flow -ftime-report %t.flow_small.js 2>&1 | %FileCheck --check-prefix=CHKFLOW %s
// RUN: %hermes -Od -Xg3 -dump-bytecode -parse-flow -ftime-report %t.flow_small.js 2>&1 | %FileCheck --check-prefix=CHKFLOW_DUMP %s

"use strict";

function captureStack() {
  return HermesInternal.getCallStack();
}

function outerCall() {
  var f = function innerClosure() {
    return captureStack();
  };
  return f();
}

print(outerCall());

var globalEvalRes = (0, eval)("function g() { return 40; } g();");
var directEvalRes = (function() {
  return eval("function h() { return 2; } h();");
})();
print("eval-res:", globalEvalRes + directEvalRes);

// CHKIR_OPT: Full opts
// CHKIR_OPT: HBC Lowering
// CHKIR_OPT: eval-res: 42

// CHKIR: HBC Lowering
// CHKIR: eval-res: 42

// CHKDIRECT-NOT: Full opts
// CHKDIRECT-NOT: Debug opts
// CHKDIRECT-NOT: HBC Lowering
// CHKDIRECT: captureStack:
// CHKDIRECT-NEXT: innerClosure:
// CHKDIRECT-NEXT: outerCall:
// CHKDIRECT: eval-res: 42
// CHKDIRECT-NOT: Full opts
// CHKDIRECT-NOT: Debug opts
// CHKDIRECT-NOT: HBC Lowering

// CHKEVAL: eval-res: 42

// CHKG3ERR: Error! Full debug info is not compatible with full optimization

// CHKODCUSTOMERR: Error! -Od is not compatible with -Xcustom-opt

// CHKODOERR: may only occur zero or one times

// CHKHERMESC_IR: Full opts
// CHKHERMESC_IR: HBC Lowering
// CHKHERMESC_IR: Bytecode File Information:

// CHKDIRECT_DUMP-NOT: Full opts
// CHKDIRECT_DUMP-NOT: Debug opts
// CHKDIRECT_DUMP-NOT: HBC Lowering
// CHKDIRECT_DUMP: Bytecode File Information:
// CHKDIRECT_DUMP: Function<innerClosure>(

// CHKOD_IR_FALLBACK-NOT: Full opts
// CHKOD_IR_FALLBACK: HBC Lowering
// CHKOD_IR_FALLBACK: eval-res: 42

// CHKFLOW-NOT: Full opts
// CHKFLOW: HBC Lowering
// CHKFLOW: flow-lazy: 200

// CHKFLOW_DUMP-NOT: Full opts
// CHKFLOW_DUMP: HBC Lowering
// CHKFLOW_DUMP: Bytecode File Information:
// CHKFLOW_DUMP: Function<big>(
