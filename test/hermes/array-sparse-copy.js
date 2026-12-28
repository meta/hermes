/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// The operations that copy the elements of a whole array: `concat`, `apply`,
// the spread syntax, `for-of`, `Array.from` and typed arrays. They read the
// elements of a dense and of a sparse array directly, and look for the value of
// a hole in the prototypes.

print('copy elements');
// CHECK-LABEL: copy elements

function args() {
  return Array.prototype.slice.call(arguments);
}

// \return the indices and values of the elements of `arr`, and its length.
function show(arr) {
  return Object.keys(arr).map(function (key) {
    return key + ':' + arr[key];
  }).join() + '/' + arr.length;
}

function copyAll(make) {
  print('concat', show([].concat(make(), ['end'])));
  print('concat to', show(make().concat(['end'])));
  print('apply', show(args.apply(null, make())));
  print('spread', show([0, ...make()]));
  var values = '';
  for (var value of make())
    values += value + ',';
  print('for-of', values);
  print('from', show(Array.from(make())));
  print('typed', new Float64Array(make()).join());
}

function dense() {
  return [1, , 3];
}
copyAll(dense);
// CHECK-NEXT: concat 0:1,2:3,3:end/4
// CHECK-NEXT: concat to 0:1,2:3,3:end/4
// CHECK-NEXT: apply 0:1,1:undefined,2:3/3
// CHECK-NEXT: spread 0:0,1:1,2:undefined,3:3/4
// CHECK-NEXT: for-of 1,undefined,3,
// CHECK-NEXT: from 0:1,1:undefined,2:3/3
// CHECK-NEXT: typed 1,NaN,3

// Sparse because of the attributes of an element. This one is a getter.
function sparse() {
  var arr = [1, , 3, 4];
  Object.defineProperty(arr, 2, {
    get: function () { return this.length * 10; },
    configurable: true,
    enumerable: true,
  });
  Object.defineProperty(arr, 3, {writable: false});
  return arr;
}
copyAll(sparse);
// CHECK-NEXT: concat 0:1,2:40,3:4,4:end/5
// CHECK-NEXT: concat to 0:1,2:40,3:4,4:end/5
// CHECK-NEXT: apply 0:1,1:undefined,2:40,3:4/4
// CHECK-NEXT: spread 0:0,1:1,2:undefined,3:40,4:4/5
// CHECK-NEXT: for-of 1,undefined,40,4,
// CHECK-NEXT: from 0:1,1:undefined,2:40,3:4/4
// CHECK-NEXT: typed 1,NaN,40,4

print('with inherited elements');
// CHECK-LABEL: with inherited elements
Array.prototype[1] = 20;
copyAll(dense);
// CHECK-NEXT: concat 0:1,1:20,2:3,3:end/4
// CHECK-NEXT: concat to 0:1,1:20,2:3,3:end/4
// CHECK-NEXT: apply 0:1,1:20,2:3/3
// CHECK-NEXT: spread 0:0,1:1,2:20,3:3/4
// CHECK-NEXT: for-of 1,20,3,
// CHECK-NEXT: from 0:1,1:20,2:3/3
// CHECK-NEXT: typed 1,20,3
copyAll(sparse);
// CHECK-NEXT: concat 0:1,1:20,2:40,3:4,4:end/5
// CHECK-NEXT: concat to 0:1,1:20,2:40,3:4,4:end/5
// CHECK-NEXT: apply 0:1,1:20,2:40,3:4/4
// CHECK-NEXT: spread 0:0,1:1,2:20,3:40,4:4/5
// CHECK-NEXT: for-of 1,20,40,4,
// CHECK-NEXT: from 0:1,1:20,2:40,3:4/4
// CHECK-NEXT: typed 1,20,40,4
delete Array.prototype[1];
Object.defineProperty(Object.prototype, 1, {
  get: function () { return this.length * 100; },
  configurable: true,
});
copyAll(dense);
// CHECK-NEXT: concat 0:1,1:300,2:3,3:end/4
// CHECK-NEXT: concat to 0:1,1:300,2:3,3:end/4
// CHECK-NEXT: apply 0:1,1:300,2:3/3
// CHECK-NEXT: spread 0:0,1:1,2:300,3:3/4
// CHECK-NEXT: for-of 1,300,3,
// CHECK-NEXT: from 0:1,1:300,2:3/3
// CHECK-NEXT: typed 1,300,3
copyAll(sparse);
// CHECK-NEXT: concat 0:1,1:400,2:40,3:4,4:end/5
// CHECK-NEXT: concat to 0:1,1:400,2:40,3:4,4:end/5
// CHECK-NEXT: apply 0:1,1:400,2:40,3:4/4
// CHECK-NEXT: spread 0:0,1:1,2:400,3:40,4:4/5
// CHECK-NEXT: for-of 1,400,40,4,
// CHECK-NEXT: from 0:1,1:400,2:40,3:4/4
// CHECK-NEXT: typed 1,400,40,4
delete Object.prototype[1];

print('with other prototypes');
// CHECK-LABEL: with other prototypes
var log = [];
var proxy = new Proxy([], {
  get: function (target, key, receiver) {
    log.push('get ' + String(key));
    return key === '1' ? 'from Proxy' : Reflect.get(target, key, receiver);
  },
  has: function (target, key) {
    log.push('has ' + String(key));
    return key === '1' || Reflect.has(target, key);
  },
});
[dense, sparse].forEach(function (make) {
  var arr = Object.setPrototypeOf(make(), proxy);
  log = [];
  print(show([].concat(arr)), log.join());
  log = [];
  print(show(args.apply(null, arr)), log.join());
  arr = Object.setPrototypeOf(make(), null);
  print(show([].concat(arr)));
  print(show(args.apply(null, arr)));
});
// CHECK-NEXT: 0:1,1:from Proxy,2:3/3 get Symbol(Symbol.isConcatSpreadable),has 1,get 1
// CHECK-NEXT: 0:1,1:from Proxy,2:3/3 get 1
// CHECK-NEXT: 0:1,2:3/3
// CHECK-NEXT: 0:1,1:undefined,2:3/3
// CHECK-NEXT: 0:1,1:from Proxy,2:40,3:4/4 get Symbol(Symbol.isConcatSpreadable),has 1,get 1
// CHECK-NEXT: 0:1,1:from Proxy,2:40,3:4/4 get 1
// CHECK-NEXT: 0:1,2:40,3:4/4
// CHECK-NEXT: 0:1,1:undefined,2:40,3:4/4

print('changed during the copy');
// CHECK-LABEL: changed during the copy
// A getter makes its array sparse, after it, and changes its length.
function changing(change) {
  var arr = [1, 2, 3, 4, 5];
  Object.defineProperty(arr, 1, {
    get: function () { change(arr); return 'getter'; },
    configurable: true,
    enumerable: true,
  });
  return arr;
}
copyAll(function () {
  return changing(function (arr) { arr[3] = 'changed'; delete arr[2]; });
});
// CHECK-NEXT: concat 0:1,1:getter,3:changed,4:5,5:end/6
// CHECK-NEXT: concat to 0:1,1:getter,3:changed,4:5,5:end/6
// CHECK-NEXT: apply 0:1,1:getter,2:undefined,3:changed,4:5/5
// CHECK-NEXT: spread 0:0,1:1,2:getter,3:undefined,4:changed,5:5/6
// CHECK-NEXT: for-of 1,getter,undefined,changed,5,
// CHECK-NEXT: from 0:1,1:getter,2:undefined,3:changed,4:5/5
// CHECK-NEXT: typed 1,NaN,NaN,NaN,5
copyAll(function () {
  return changing(function (arr) { arr.length = 3; });
});
// CHECK-NEXT: concat 0:1,1:getter,2:3,5:end/6
// CHECK-NEXT: concat to 0:1,1:getter,2:3,5:end/6
// CHECK-NEXT: apply 0:1,1:getter,2:3,3:undefined,4:undefined/5
// CHECK-NEXT: spread 0:0,1:1,2:getter,3:3/4
// CHECK-NEXT: for-of 1,getter,3,
// CHECK-NEXT: from 0:1,1:getter,2:3/3
// CHECK-NEXT: typed 1,NaN,3
// The getter of the prototype does that to a dense array.
Object.defineProperty(Array.prototype, 1, {
  get: function () {
    if (this.length === 4)
      Object.defineProperty(this, 3, {value: 'changed', enumerable: false});
    return 'inherited';
  },
  set: function () {},
  configurable: true,
});
copyAll(function () { return [1, , 3, 4]; });
// CHECK-NEXT: concat 0:1,1:inherited,2:3,3:changed,4:end/5
// CHECK-NEXT: concat to 0:1,1:inherited,2:3,3:changed,4:end/5
// CHECK-NEXT: apply 0:1,1:inherited,2:3,3:changed/4
// CHECK-NEXT: spread 0:0,1:1,2:inherited,3:3,4:changed/5
// CHECK-NEXT: for-of 1,inherited,3,changed,
// CHECK-NEXT: from 0:1,1:inherited,2:3,3:changed/4
// CHECK-NEXT: typed 1,NaN,3,NaN
delete Array.prototype[1];
