/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O -target=HBC %s 2>&1 | %FileCheck --match-full-lines %s
// RUN: %hermes -O -target=HBC %s -lazy 2>&1 | %FileCheck --match-full-lines %s
// XFAIL: windows
// UNSUPPORTED: ubsan || asan

// Accessing an environment more than 255 links away cannot be encoded.
// Each default parameter captures the preceding parameter, so the chain
// contains real environments even when the compiler elides empty scopes.
// Sanitized builds hit the parser's nesting limit first.
const depth = 257;
let source = '"use strict";\nfunction chain(p0) {\n  return ';
for (let i = 1; i <= depth; ++i) {
  source += `(p${i} = p${i - 1}) =>\n`;
}
source += `() => p0;
}
let next = chain(1);
for (let i = 0; i <= ${depth}; ++i) {
  next = next();
}
print(next);`;
try {
  eval(source);
} catch (e) {
  print(e);
}

// CHECK: SyntaxError: {{[0-9]+}}:{{[0-9]+}}:Variable environment is out-of-reach
