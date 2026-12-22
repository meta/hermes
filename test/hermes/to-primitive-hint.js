/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -target=HBC %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s
// Check that toPrimitive() is called with the correct hint

var x = {
    toString: function() { return "toString"; },
    valueOf: function() { return "valueOf"; }
};

print(String(x));
//CHECK: toString
print(x + "");
//CHECK-NEXT: valueOf

// The same for a @@toPrimitive method, which gets the hint as its argument.
var hints = [];
var y = {
    [Symbol.toPrimitive]: function(hint) {
        hints.push(hint);
        return 1;
    }
};
function check(name, value) {
    print(name, value, hints.join());
    hints = [];
}

check("string", [String(y), `${y}`, {1: "a"}[y]]);
//CHECK-NEXT: string 1,1,a string,string,string
check("number", [+y, y - 1, y < 2, Math.abs(y), Number(y)]);
//CHECK-NEXT: number 1,0,true,1,1 number,number,number,number,number
check("default", [y + "", y + 1, y == 1]);
//CHECK-NEXT: default 1,2,true default,default,default
