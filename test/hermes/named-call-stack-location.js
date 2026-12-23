/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 -g2 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -g2 %s | %FileCheck --match-full-lines %s

function printColumn(label, error) {
  print(label + ': ' + error.stack.split('\n')[1].match(/:(\d+)\)$/)[1]);
}

var fn = 0;
var obj = {method: 0};
var key = 'method';

try { fn(); } catch (e) { printColumn('identifier', e); }
// CHECK: identifier: 7
try { obj.method(); } catch (e) { printColumn('named member', e); }
// CHECK-NEXT: named member: 11
try { obj?.method(); } catch (e) { printColumn('optional object', e); }
// CHECK-NEXT: optional object: 12
try { new obj.method(); } catch (e) { printColumn('new with parentheses', e); }
// CHECK-NEXT: new with parentheses: 7
try { new obj.method; } catch (e) { printColumn('new without parentheses', e); }
// CHECK-NEXT: new without parentheses: 7

// Unnamed callees still point to the call site, not to a subexpression.
try { obj[key](); } catch (e) { printColumn('computed member', e); }
// CHECK-NEXT: computed member: 15
try { obj.method?.(); } catch (e) { printColumn('optional callee', e); }
// CHECK-NEXT: optional callee: 19
try { (0, obj.method)(); } catch (e) { printColumn('sequence', e); }
// CHECK-NEXT: sequence: 22

// An explicitly parenthesized callee retains the call-site location.
try { (fn)(); } catch (e) { printColumn('parenthesized identifier', e); }
// CHECK-NEXT: parenthesized identifier: 11
try { (obj.method)(); } catch (e) { printColumn('parenthesized member', e); }
// CHECK-NEXT: parenthesized member: 19
