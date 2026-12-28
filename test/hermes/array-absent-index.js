/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Reading an element that an object with indexed elements does not have, or
// testing for it with `in`, continues with the prototype, except in a typed array.
// Assigning to it does too, even in a typed array, which is a bug (dz
// 01a2a5fd-90cc). Assigning to an element that exists does not.

print('absent index');
// CHECK-LABEL: absent index

// \return what reading `key` of `obj` gives, and if it is `in` it.
function look(obj, key) {
  var value;
  try {
    value = obj[key];
  } catch (e) {
    value = 'throws ' + e;
  }
  var has;
  try {
    has = key in obj;
  } catch (e) {
    has = 'throws ' + e;
  }
  return value + ' ' + has;
}

// A hole, an index past the end, and an empty array, without a prototype that
// has the element, and without a prototype.
print(look([1, , 3], 1), look([1, , 3], 7), look([], 0));
// CHECK-NEXT: undefined false undefined false undefined false
var orphan = [1, , 3];
Object.setPrototypeOf(orphan, null);
print(look(orphan, 0), look(orphan, 1), look(orphan, 7));
// CHECK-NEXT: 1 true undefined false undefined false

// An element of the prototype, of the one after it, and of a sparse one.
var parent = [10, 11, , 13];
var child = [, 21];
Object.setPrototypeOf(child, parent);
print(look(child, 0), look(child, 1), look(child, 2), look(child, 3));
// CHECK-NEXT: 10 true 21 true undefined false 13 true
Object.defineProperty(parent, 1000, {value: 14});
print(look(child, 0), look(child, 1000), look(child, 1001));
// CHECK-NEXT: 10 true 14 true undefined false
Object.prototype[1001] = 'object';
print(look(child, 1001), look([], 1001), look(orphan, 1001));
// CHECK-NEXT: object true object true undefined false

// Elements with other attributes, one of them after the end.
var attributes = [1, 2, , 4];
Object.defineProperty(attributes, 1, {enumerable: false});
Object.defineProperty(attributes, 2, {get: function () { return 'getter'; }});
Object.defineProperty(attributes, 9, {value: 'nine'});
print(look(attributes, 0), look(attributes, 1), look(attributes, 2));
// CHECK-NEXT: 1 true 2 true getter true
print(look(attributes, 3), look(attributes, 4), look(attributes, 9));
// CHECK-NEXT: 4 true undefined false nine true
print(look(Object.create(attributes), 2), look(Object.create(attributes), 9));
// CHECK-NEXT: getter true nine true

// Other objects with indexed elements.
(function () {
  print(look(arguments, 0), look(arguments, 1), look(arguments, 1001));
})('arg');
// CHECK-NEXT: arg true undefined false object true
String.prototype[5] = 'string';
print(look(new String('ab'), 1), look(new String('ab'), 2),
    look(new String('ab'), 5));
// CHECK-NEXT: b true undefined false string true
delete String.prototype[5];
print(look(new Uint8Array(2), 1), look(new Uint8Array(2), 2));
// CHECK-NEXT: 0 true undefined false
delete Object.prototype[1001];

// A getter gets the object that is read, or the receiver.
var calls = 0;
var withGetter = {
  get 5() {
    ++calls;
    return this === reader ? 'reader' : this;
  },
};
var middle = [, 1];
Object.setPrototypeOf(middle, withGetter);
var reader = [1, 2, 3];
Object.setPrototypeOf(reader, middle);
print(look(reader, 5), calls);
// CHECK-NEXT: reader true 1
print(Reflect.get(reader, 5, 'receiver'), calls);
// CHECK-NEXT: receiver 2
Object.defineProperty(withGetter, 6, {set: function (v) {}});
print(look(reader, 6));
// CHECK-NEXT: undefined true

// A Proxy gets one call for each access, with the key as a string.
var log = [];
var proxy = new Proxy({7: 'target'}, {
  get: function (target, key, receiver) {
    log.push('get ' + typeof key + ' ' + key + ' ' + (receiver === reader));
    if (key === '9')
      throw 'get';
    return target[key];
  },
  has: function (target, key) {
    log.push('has ' + typeof key + ' ' + key);
    if (key === '9')
      throw 'has';
    return key in target;
  },
});
Object.setPrototypeOf(middle, proxy);
print(look(reader, 7), '|', look(reader, 8), '|', look(reader, 9));
// CHECK-NEXT: target true | undefined false | throws get throws has
print(log.join(', '));
// CHECK-NEXT: get string 7 true, has string 7, get string 8 true, has string 8, get string 9 true, has string 9

// `super` reads from the array, but the getter gets `this`.
var superGetter = Object.defineProperty([1, , 3], 3, {
  get: function () { return this.name; },
});
var method = {
  __proto__: superGetter,
  name: 'method',
  readSuper(key) { return super[key]; },
};
print(method.readSuper(0), method.readSuper(1), method.readSuper(3));
// CHECK-NEXT: 1 undefined method
Object.setPrototypeOf(superGetter, withGetter);
print(method.readSuper(5) === method);
// CHECK-NEXT: true

// 2 ** 32 - 1 is not an index, but the name of a property.
var last = [1];
last[4294967295] = 'name';
print(look(last, 4294967295), look([1], 4294967295), last.length);
// CHECK-NEXT: name true undefined false 1

// A function that has not been compiled yet.
Object.setPrototypeOf(middle, function lazy() { return 1; });
print(look(reader, 5));
// CHECK-NEXT: undefined false
middle.__proto__[5] = 'function';
print(look(reader, 5));
// CHECK-NEXT: function true

print('assign to an absent index');
// CHECK-LABEL: assign to an absent index

// Assignments with an index that is not a constant, in both modes.
function assign(obj, key, value) {
  obj[key] = value;
}
function strictAssign(obj, key, value) {
  'use strict';
  obj[key] = value;
}
// \return the messages of the errors, and then what the assignments left in
// `obj`: the property, and the length.
function put(obj, key, value) {
  var res = '';
  [assign, strictAssign].forEach(function (func) {
    try {
      func(obj, key, value);
    } catch (e) {
      res += (e.message || e) + '; ';
    }
  });
  var desc = Object.getOwnPropertyDescriptor(obj, key);
  return res + (desc ? 'own ' + desc.value : 'none') +
      ('length' in obj ? ' length ' + obj.length : '');
}

// \return arrays that do not have the element 5: with a hole there, one that is
// too short, an empty one, and a sparse one.
function without5() {
  var sparse = [1];
  sparse[5000000] = 2;
  return [[0, 1, 2, 3, 4, , 6], [0, 1], [], sparse];
}
function putAll(change) {
  without5().forEach(function (arr) {
    if (change)
      change(arr);
    print(put(arr, 5, 'new'));
  });
}
putAll();
// CHECK-NEXT: own new length 7
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 5000001
putAll(function (arr) { Object.setPrototypeOf(arr, null); });
// CHECK-NEXT: own new length 7
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 5000001
putAll(function (arr) { Object.preventExtensions(arr); });
// CHECK-NEXT: cannot add a new property; none length 7
// CHECK-NEXT: cannot add a new property; none length 2
// CHECK-NEXT: cannot add a new property; none length 0
// CHECK-NEXT: cannot add a new property; none length 5000001
putAll(function (arr) {
  Object.defineProperty(arr, 'length', {writable: false});
});
// CHECK-NEXT: own new length 7
// CHECK-NEXT: Cannot assign to read-only property 'length'; none length 2
// CHECK-NEXT: Cannot assign to read-only property 'length'; none length 0
// CHECK-NEXT: own new length 5000001

// A property of the prototype decides, unless it is a writable value.
putAll(function (arr) { Object.setPrototypeOf(arr, [0, 1, 2, 3, 4, 'old']); });
// CHECK-NEXT: own new length 7
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 6
// CHECK-NEXT: own new length 5000001
putAll(function (arr) {
  Object.setPrototypeOf(arr, Object.freeze([0, 1, 2, 3, 4, 'old']));
});
// CHECK-NEXT: Cannot assign to read-only property 5; none length 7
// CHECK-NEXT: Cannot assign to read-only property 5; none length 2
// CHECK-NEXT: Cannot assign to read-only property 5; none length 0
// CHECK-NEXT: Cannot assign to read-only property 5; none length 5000001
var sets = [];
var withSetter = Object.defineProperty([], 5, {
  set: function (value) {
    'use strict';
    sets.push(value, this.length);
  },
});
putAll(function (arr) { Object.setPrototypeOf(arr, withSetter); });
// CHECK-NEXT: none length 7
// CHECK-NEXT: none length 2
// CHECK-NEXT: none length 0
// CHECK-NEXT: none length 5000001
print(sets.join());
// CHECK-NEXT: new,7,new,7,new,2,new,2,new,0,new,0,new,5000001,new,5000001
// Also if the array cannot have new elements.
sets = [];
putAll(function (arr) {
  Object.preventExtensions(Object.setPrototypeOf(arr, withSetter));
});
// CHECK-NEXT: none length 7
// CHECK-NEXT: none length 2
// CHECK-NEXT: none length 0
// CHECK-NEXT: none length 5000001
print(sets.length);
// CHECK-NEXT: 16
log = [];
var setProxy = new Proxy({}, {
  set: function (target, key, value, receiver) {
    log.push(typeof key, key, value, receiver.length);
    return false;
  },
});
putAll(function (arr) { Object.setPrototypeOf(arr, setProxy); });
// CHECK-NEXT: Proxy trap returned false for property; none length 7
// CHECK-NEXT: Proxy trap returned false for property; none length 2
// CHECK-NEXT: Proxy trap returned false for property; none length 0
// CHECK-NEXT: Proxy trap returned false for property; none length 5000001
print(log.length, log.slice(0, 4).join());
// CHECK-NEXT: 32 string,5,new,7

// Other objects with indexed elements.
(function () {
  print(put(arguments, 5, 'new'), put(arguments, 0, 'changed'));
})('arg');
// CHECK-NEXT: own new length 1 own changed length 1
print(put(new String('ab'), 5, 'new'), put(new Uint8Array(2), 5, 1));
// CHECK-NEXT: own new length 2 none length 2

// 2 ** 32 - 1 is not an index.
print(put([1], 4294967295, 'name'));
// CHECK-NEXT: own name length 1

print('assign to an element');
// CHECK-LABEL: assign to an element

print(put([1, 2], 1, 'new'), put(Object.freeze([1, 2]), 1, 'new'));
// CHECK-NEXT: own new length 2 Cannot assign to read-only property; own 2 length 2
print(put(new String('ab'), 1, 'new'));
// CHECK-NEXT: Cannot assign to read-only property; own b length 2
print(put(new Uint8Array(2), 1, 258), put(new Float64Array(2), 1, '1.5'));
// CHECK-NEXT: own 2 length 2 own 1.5 length 2
print(put(new Uint8ClampedArray(2), 1, 300), put(new BigInt64Array(2), 1, 7n));
// CHECK-NEXT: own 255 length 2 own 7 length 2
print(put(new BigInt64Array(2), 1, 7), '|', put(new Int8Array(2), 1, 7n));
// CHECK-NEXT: invalid argument to BigInt(); invalid argument to BigInt(); own 0 length 2 | Cannot convert BigInt to number; Cannot convert BigInt to number; own 0 length 2
print(put(new BigInt64Array(2), 1, true), put(new Int16Array(2), 1, true));
// CHECK-NEXT: own 1 length 2 own 1 length 2
print(put(new BigInt64Array(2), 1, 2n ** 70n - 5n),
    put(new BigUint64Array(2), 1, -1n));
// CHECK-NEXT: own -5 length 2 own 18446744073709551615 length 2
// The conversion of the value runs after the test of the index.
var calls2 = 0;
var converted = {
  valueOf: function () {
    ++calls2;
    return 3;
  },
};
print(put(new Uint8Array(2), 1, converted), calls2);
// CHECK-NEXT: own 3 length 2 2
