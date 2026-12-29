/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Runtime tests: eval(), new Function(), lazy function with import(), non-erasable
// TS under -transform-ts -lazy, and ECMAScript computed-key ordering.
// RUN: %hermes -Od -eager %s | %FileCheck --match-full-lines %s
// RUN: %hermes -Od -lazy %s | %FileCheck --match-full-lines %s

// Direct unsupported-AST compile diagnostics (eager & dead branches & accessors).
// RUN: (! echo 'import("x");' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo 'if (false) { import("x"); }' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo 'if (false) { (() => import("x"))(); }' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo 'if (false) { class C { static { import("x"); } } }' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo '({ get a() { return import("x"); }, a: 0, ["b"]: 1 });' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// RUN: (! echo '({ get a() { return import("x"); }, a: 0, ...{} });' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-IMPORT %s
// Forced -lazy defers the discarded accessor body because the threshold is 0:
// RUN: echo '({ get a() { return import("x"); }, a: 0, ["b"]: 1 });' | %hermes -Od -lazy -
// Plain-object overwritten accessors (no computed key or spread) still compile:
// RUN: echo '({ get a() { return import("x"); }, a: 0 });' | %hermesc -Od -eager -dump-bytecode - > /dev/null
// RUN: echo '({ get a() { y; let y = 1; }, a: 0 });' | %hermesc -Od -eager -Xenable-tdz -Xes6-block-scoping -dump-bytecode - > /dev/null
// Dead-arm TDZ error under eager and lazy (invoked):
// RUN: (! echo 'function f() { if (false) { x; } let x = 1; } f();' | %hermes -Od -eager -Xenable-tdz -Xes6-block-scoping - 2>&1) | %FileCheck --check-prefix=ERR-TDZ %s
// RUN: (! echo 'function f() { if (false) { x; } let x = 1; } f();' | %hermes -Od -lazy -Xenable-tdz -Xes6-block-scoping - 2>&1) | %FileCheck --check-prefix=ERR-TDZ-RT %s
// Sema-rejected constructs stay rejected without IR fallback:
// RUN: (! echo '"use strict"; with ({}) {}' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-WITH %s
// RUN: (! echo 'import.meta;' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-META %s
// RUN: (! echo 'using x = {};' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-USING %s
// RUN: (! echo '++f();' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-UPDATE %s
// RUN: (! echo 'export default 1;' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-ESM %s
// RUN: (! echo 'import x from "y";' | %hermesc -Od -eager -dump-bytecode - 2>&1) | %FileCheck --check-prefix=ERR-ESM %s
// Lazy function containing import("x") defers error until first call:
// RUN: echo 'function lazyBad() { return import("x"); } print("before-call"); try { lazyBad(); print("UNEXPECTED"); } catch (e) { print("lazy-import:", e.name); }' | %hermes -Od -lazy - | %FileCheck --check-prefix=LAZY-IMPORT %s
// Dead-branch arguments.#x and live arguments.#x (must not crash cast<IdentifierNode>):
// RUN: echo 'class C { #x = 1; m() { if (false) { arguments.#x; } return 42; } live() { try { return arguments.#x; } catch (e) { return e.name; } } } var c = new C(); print(c.m(), c.live());' | %hermes -Od -eager - | %FileCheck --check-prefix=PRIV-ARGS %s
// RUN: echo 'class C { #x = 1; m() { if (false) { arguments.#x; } return 42; } live() { try { return arguments.#x; } catch (e) { return e.name; } } } var c = new C(); print(c.m(), c.live());' | %hermes -Od -lazy - | %FileCheck --check-prefix=PRIV-ARGS %s
// Non-erasable TypeScript inside a lazy function throws SyntaxError cleanly (no null-AST crash):
// RUN: (! echo 'function f() { enum E { A } } f();' | %hermes -Od -transform-ts -lazy - 2>&1) | %FileCheck --check-prefix=ERR-TS %s

// LAZY-IMPORT: before-call
// LAZY-IMPORT-NEXT: lazy-import: SyntaxError
// PRIV-ARGS: 42 TypeError
// ERR-IMPORT: {{.*}}error: Invalid expression encountered
// ERR-TDZ: {{.*}}error: TDZ violation: reading from uninitialized variable 'x'
// ERR-TDZ-RT: {{.*}}SyntaxError:{{.*}}TDZ violation: reading from uninitialized variable 'x'
// ERR-WITH: {{.*}}error: 'with' statement is not allowed in strict mode
// ERR-META: {{.*}}error: 'import.meta' is currently unsupported
// ERR-USING: {{.*}}error: using declarations are not yet supported
// ERR-UPDATE: {{.*}}error: invalid operand in update operation
// ERR-ESM: {{.*}}error: {{.*}}requires module mode
// ERR-TS: {{.*}}SyntaxError:{{.*}}TypeScript enums are not supported with --transform-ts

// 1. Runtime eval() and new Function() reject import("x") with SyntaxError.
try {
  eval('import("x")');
  print('eval-import: UNEXPECTED');
} catch (e) {
  print('eval-import:', e.name);
}
// CHECK: eval-import: SyntaxError

try {
  new Function('return import("x");')();
  print('fn-import: UNEXPECTED');
} catch (e) {
  print('fn-import:', e.name);
}
// CHECK: fn-import: SyntaxError

// 2. Deeply nested try/finally inside a constant-false branch compiles in
//    linear O(N) time (no 2^N finalizer duplication) while still reporting
//    errors inside dead finalizers.
(function testDeadNestedFinally() {
  var depth = 30;
  var src = 'if (false) { ' + 'try {} finally { '.repeat(depth) + 'f();' +
      ' }'.repeat(depth) + ' } 42;';
  print('deadFinally30:', eval(src));
  // CHECK: deadFinally30: 42

  try {
    eval('if (false) { try {} finally { try {} finally { import("x"); } } }');
    print('deadFinallyErr: UNEXPECTED');
  } catch (e) {
    print('deadFinallyErr:', e.name);
  }
  // CHECK: deadFinallyErr: SyntaxError
})();

// 3. Computed property key ordering preserves ECMAScript key-before-value
//    ToPropertyKey coercion.
(function testComputedKeyOrder() {
  const log = [];
  const key = {
    toString() {
      log.push('key');
      return 'x';
    }
  };
  ({ [key]: log.push('value') });
  print('compKeyOrder:', log.join(','));
})();
// CHECK: compKeyOrder: key,value
