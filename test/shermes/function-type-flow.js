/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %shermes -typed -exec %s | %FileCheck --match-full-lines %s
// RUN: %shermes -typed -O0 -dump-ir %s | %FileCheck --check-prefix=IR %s

(function main() {

function foo(x: number|string): number { return 2; }
function bar(x: number): number|string { return x; }

// Ensure foo flows into bar.
// foo's function type is a subtype of bar's (DS5: the parameter type is
// contravariant and the return type covariant), so foo's value is stored as
// it is, with neither a narrow nor a runtime CheckedTypeCast.
bar = foo;
// IR-LABEL: function main(
// IR: [[FOO:%[0-9]+]] = LoadFrameInst (:function((string|number) => number)) %{{[0-9]+}}: environment, [%VS{{[0-9]+}}.foo]: function((string|number) => number)
// IR-NEXT: StoreFrameInst %{{[0-9]+}}: environment, [[FOO]]: function((string|number) => number), [%VS{{[0-9]+}}.bar]: function((number) => string|number)

print(bar(1));
// CHECK: 2

})();
