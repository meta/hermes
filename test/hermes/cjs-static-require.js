/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -commonjs %s %S/cjs-static-require-dep.js | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 -commonjs %s %S/cjs-static-require-dep.js | %FileCheck --match-full-lines %s
// RUN: %hermes -Xjit=off -Og -fstatic-require -commonjs %s %S/cjs-static-require-dep.js | %FileCheck --match-full-lines %s
// RUN: %hermes -Xjit=off -O -fstatic-require -commonjs %s %S/cjs-static-require-dep.js | %FileCheck --match-full-lines %s
// RUN: %hermes -Xjit=off -O4 -fstatic-require -commonjs %s %S/cjs-static-require-dep.js | %FileCheck --match-full-lines %s
// RUN: %hermes -Og -fstatic-require -commonjs -dump-bytecode %s %S/cjs-static-require-dep.js | %FileCheck --check-prefix=BC %s
// RUN: %hermes -O -fstatic-require -commonjs -dump-bytecode %s %S/cjs-static-require-dep.js | %FileCheck --check-prefix=BC %s
// RUN: %hermes -O4 -fstatic-require -commonjs -dump-bytecode %s %S/cjs-static-require-dep.js | %FileCheck --check-prefix=BC %s

// Two modules whose require() calls -fstatic-require resolves at compile
// time. -O0 runs no optimization passes, so its calls stay dynamic. The JIT
// cannot run a statically resolved require() yet (dz issue 01a2a635), so the
// static runs turn it off.

var dep = require('./cjs-static-require-dep.js');
print('main', dep.greet('world'), dep.count());
print('same', require('./cjs-static-require-dep.js') === dep);

// CHECK: dep loaded
// CHECK-NEXT: main hello world 1
// CHECK-NEXT: same true

// BC: CommonJS module count (static): 2
