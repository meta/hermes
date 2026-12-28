/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// A TypedArray handles every canonical numeric key itself (ES2026 10.4.5):
// a key that is not a valid integer index, such as "-0", "1.5", "-1", "NaN"
// or an index out of range, never reaches the prototype chain.

'use strict';

print('typedarray-numeric-keys');
// CHECK-LABEL: typedarray-numeric-keys

function tryRun(f) {
  try {
    return f();
  } catch (e) {
    return e.name;
  }
}

var keys = ['3', '-0', '-1', '1.5', 'NaN', 'Infinity', '-Infinity',
            '4294967295', '1e+21'];
keys.forEach(function (k) { Object.prototype[k] = 'P'; });
// Not canonical, so an ordinary key.
Object.prototype['1e3'] = 'P';

var ta = new Int8Array(3);
print(keys.map(function (k) { return k in ta; }).join());
// CHECK-NEXT: false,false,false,false,false,false,false,false,false
print(keys.map(function (k) { return String(ta[k]); }).join());
// CHECK-NEXT: undefined,undefined,undefined,undefined,undefined,undefined,undefined,undefined,undefined
print(ta.NaN, ta.Infinity, ta['-0'], ta['1.5'], ta[-1], ta[1.5], ta[NaN]);
// CHECK-NEXT: undefined undefined undefined undefined undefined undefined undefined
print(3 in ta, -1 in ta, 0 in ta, '0' in ta, '1e3' in ta, ta['1e3']);
// CHECK-NEXT: false false true true true P

// The lookup also stops at a TypedArray deeper in the prototype chain.
var child = Object.create(ta);
print(child['1.5'], '1.5' in child, child[3], 3 in child);
// CHECK-NEXT: undefined false undefined false

keys.forEach(function (k) { delete Object.prototype[k]; });
delete Object.prototype['1e3'];

// Inherited setters do not run, and no own property is created.
var setterCalls = '';
['5', '-1', '1.5', 'NaN', '-0'].forEach(function (k) {
  Object.defineProperty(Object.prototype, k, {
    set: function (v) { setterCalls += k + ';'; },
    configurable: true,
  });
});
ta[5] = 1;
ta['-1'] = 1;
ta[1.5] = 1;
ta.NaN = 1;
ta['-0'] = 1;
child[5] = 1;
child['1.5'] = 1;
['5', '-1', '1.5', 'NaN', '-0'].forEach(function (k) {
  delete Object.prototype[k];
});
print(JSON.stringify(setterCalls), Object.getOwnPropertyNames(ta).join(),
      Object.getOwnPropertyNames(child).length);
// CHECK-NEXT: "" 0,1,2 0

// A set on the TypedArray itself still converts the value. With another
// receiver it does not. (V8 converts it there too.)
var valueOfCalls = 0;
var value = { valueOf: function () { ++valueOfCalls; return 1; } };
ta['1.5'] = value;
ta[5] = value;
child['1.5'] = value;
print(valueOfCalls);
// CHECK-NEXT: 2
print(tryRun(function () { new BigInt64Array(1)['1.5'] = 1; }));
// CHECK-NEXT: TypeError

// A set does not add a property, so it succeeds on a non-extensible
// TypedArray.
var sealed = Object.preventExtensions(new Int8Array(1));
print(tryRun(function () { sealed[5] = 1; sealed['-0'] = 1; return 'ok'; }));
// CHECK-NEXT: ok

// With another receiver, the set succeeds without doing anything, and a
// TypedArray receiver rejects a new numeric property.
var receiver = {};
print(Reflect.set(new Int8Array(1), 5, value, receiver),
      Object.getOwnPropertyNames(receiver).length, valueOfCalls);
// CHECK-NEXT: true 0 2
print(Reflect.set({}, 5, 1, ta), Reflect.set({}, '-1', 1, ta));
// CHECK-NEXT: false false

// defineProperty rejects a key that is not a valid index.
print(tryRun(function () { Object.defineProperty(ta, '-1', { value: 1 }); }));
// CHECK-NEXT: TypeError
print(Reflect.defineProperty(ta, 5, { value: 1 }),
      Reflect.defineProperty(ta, '1.5', {
        value: 1, writable: true, enumerable: true, configurable: true,
      }),
      Reflect.defineProperty(ta, 0, { value: 7 }), ta[0],
      Reflect.defineProperty(ta, '1e3', { value: 8 }), ta['1e3']);
// CHECK-NEXT: false false true 7 true 8
print(Object.getOwnPropertyNames(ta).join());
// CHECK-NEXT: 0,1,2,1e3

// So do class fields, which define their properties.
print(tryRun(function () { class C extends Int8Array { NaN = 1; } new C(1); }),
      tryRun(function () { class C extends Int8Array { [5] = 1; } new C(1); }));
// CHECK-NEXT: TypeError TypeError

// delete of a key that is not a valid index succeeds.
print(delete ta['-1'], delete ta[5]);
// CHECK-NEXT: true true

// A key that is not a string or a number is one too, if its string is.
Object.prototype['7'] = 'P';
Object.prototype['true'] = 'P';
print(ta[7n], 7n in ta, ta[true], Reflect.defineProperty(ta, -1n, { value: 1 }));
// CHECK-NEXT: undefined false P false
delete Object.prototype['7'];
delete Object.prototype['true'];

// An array and an arguments object with a TypedArray as the prototype.
[[1, , 3], (function () { return arguments; })(1)].forEach(function (o) {
  Object.setPrototypeOf(o, new Int8Array(5));
  o[4] = 4;
  o[9] = 9;
  print(o[4], o[9], 9 in o, Object.getOwnPropertyNames(o).indexOf('9'));
});
// CHECK-NEXT: 4 undefined false -1
// CHECK-NEXT: 4 undefined false -1

// An assignment to a primitive that ends at a TypedArray succeeds, but one that
// would add a property does not.
var numberProto = Object.getPrototypeOf(Number.prototype);
Object.setPrototypeOf(Number.prototype, ta);
print(tryRun(function () { (5)[7] = 1; (5)['-0'] = 1; (5).NaN = 1; return 'ok'; }),
      tryRun(function () { (5)[0] = 1; }), tryRun(function () { (5).x = 1; }));
// CHECK-NEXT: ok TypeError TypeError
Object.setPrototypeOf(Number.prototype, numberProto);

// The characters of a string are read-only properties of its own.
var stringProto = Object.getPrototypeOf(String.prototype);
Object.setPrototypeOf(String.prototype, new Int8Array(1));
print([0, 1, '1', 2, '-0', 'x'].map(function (k) {
  return tryRun(function () { 'ab'[k] = 1; return 'ok'; });
}).join());
// CHECK-NEXT: TypeError,TypeError,TypeError,ok,ok,TypeError
Object.setPrototypeOf(String.prototype, stringProto);

// `super` assigns to the receiver, which refuses the key.
class Sub extends Int8Array {
  put(k, v) { super[k] = v; }
  putNaN() { super.NaN = 1; }
}
var sub = new Sub(2);
print([5, '-0', 0, 'x'].map(function (k) {
  return tryRun(function () { sub.put(k, 42); return 'ok'; });
}).join(), tryRun(function () { sub.putNaN(); }), Reflect.ownKeys(sub).join(), sub[0]);
// CHECK-NEXT: TypeError,TypeError,ok,ok TypeError 0,1,x 42

// The value is converted if the receiver is the TypedArray that handles the key,
// even if the assignment started at another object. A valid index with another
// receiver defines a property of the receiver, without a conversion.
valueOfCalls = 0;
print(Reflect.set(child, 5, value, ta), valueOfCalls);
// CHECK-NEXT: true 1
receiver = {};
print(Reflect.set(ta, 0, value, receiver), valueOfCalls, receiver[0] === value);
// CHECK-NEXT: true 1 true

// for-in skips a key that it finds in a prototype if the object does not have
// it, as V8 does.
Object.prototype['5'] = Object.prototype['-0'] = Object.prototype.foo = 1;
[ta, child].forEach(function (o) {
  var found = [];
  for (var k in o)
    found.push(k);
  print(found.join());
});
// CHECK-NEXT: 0,1,2,foo
// CHECK-NEXT: 0,1,2,foo
delete Object.prototype['5'];
delete Object.prototype['-0'];
delete Object.prototype.foo;

// A Proxy forwards the key to the TypedArray, but is not the receiver of the
// conversion.
valueOfCalls = 0;
var proxy = new Proxy(ta, {});
proxy['1.5'] = value;
proxy[5] = value;
print(valueOfCalls, '1.5' in proxy, proxy[5],
      Reflect.defineProperty(proxy, '-0', { value: 1 }));
// CHECK-NEXT: 0 false undefined false
