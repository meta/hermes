/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// Array.prototype.shift and Array.prototype.unshift move the elements of arrays
// that pass arrayFastPathCheck() directly in their storage. Check that the
// result is the same as the generic path, and that everything else still takes
// the generic path.
// Index-like properties on Array.prototype or Object.prototype disable the
// fast path, possibly for the rest of the run, so they are tested last.
// array-shift-fastpath-large.js tests large arrays and running out of memory.

// Describe value v, with objects as 'obj'.
function str(v) {
  return typeof v === 'object' && v !== null ? 'obj' : String(v);
}

// Describe array or array-like a: its length and its elements, with holes as
// '<hole>'. This does not create arrays, so it works with any index-like
// properties on the prototypes.
function d(a) {
  var s = '';
  for (var i = 0; i < a.length; i++) {
    if (i) s += ',';
    s += i in a ? str(a[i]) : '<hole>';
  }
  return 'len=' + a.length + ' [' + s + ']';
}

var shift = Array.prototype.shift;
var unshift = Array.prototype.unshift;

// Call f (shift or unshift) on a with the given arguments. Print name, the
// result or the exception, and what a looks like afterwards.
function t(name, f, a, ...args) {
  var res;
  try {
    res = str(f.apply(a, args));
  } catch (e) {
    res = 'EXC ' + e.name;
  }
  print(name + ': ' + res + ' ' + d(a));
}

print('shift');
// CHECK-LABEL: shift
var a = [1, 2.5, {}];
t('three', shift, a);
// CHECK-NEXT: three: 1 len=2 [2.5,obj]
t('two', shift, a);
// CHECK-NEXT: two: 2.5 len=1 [obj]
t('one', shift, a);
// CHECK-NEXT: one: obj len=0 []
t('empty', shift, a);
// CHECK-NEXT: empty: undefined len=0 []
t('still empty', shift, a);
// CHECK-NEXT: still empty: undefined len=0 []
a.push('x');
t('reused', shift, a);
// CHECK-NEXT: reused: x len=0 []
t('literal', shift, []);
// CHECK-NEXT: literal: undefined len=0 []
t('Array(3)', shift, new Array(3));
// CHECK-NEXT: Array(3): undefined len=2 [<hole>,<hole>]
t('arguments are ignored', shift, [1, 2], 7, 8);
// CHECK-NEXT: arguments are ignored: 1 len=1 [2]

print('unshift');
// CHECK-LABEL: unshift
var a = [];
t('none into empty', unshift, a);
// CHECK-NEXT: none into empty: 0 len=0 []
t('one into empty', unshift, a, 1);
// CHECK-NEXT: one into empty: 1 len=1 [1]
t('none', unshift, a);
// CHECK-NEXT: none: 1 len=1 [1]
t('one', unshift, a, {});
// CHECK-NEXT: one: 2 len=2 [obj,1]
t('fewer than length', unshift, [1, 2, 3, 4], 'a', 'b');
// CHECK-NEXT: fewer than length: 6 len=6 [a,b,1,2,3,4]
t('as many as length', unshift, [1, 2], 'a', 'b');
// CHECK-NEXT: as many as length: 4 len=4 [a,b,1,2]
t('more than length', unshift, [1, 2], 'a', 'b', 'c', 'd', 'e');
// CHECK-NEXT: more than length: 7 len=7 [a,b,c,d,e,1,2]
t('many into empty', unshift, [], 'a', 'b', 'c', 'd', 'e');
// CHECK-NEXT: many into empty: 5 len=5 [a,b,c,d,e]
t('undefined and null', unshift, [1], undefined, null);
// CHECK-NEXT: undefined and null: 3 len=3 [undefined,null,1]
var emptied = [1, 2, 3];
emptied.length = 0;
t('emptied', unshift, emptied, 'a', 'b');
// CHECK-NEXT: emptied: 2 len=2 [a,b]
var self = [1];
self.unshift(self, self);
print(self.length, self[0] === self, self[1] === self, self[2]);
// CHECK-NEXT: 3 true true 1
// Leave spare capacity, so that there is no reallocation.
var spare = [1, 2, 3, 4, 5, 6, 7, 8, 9];
spare.length = 3;
t('spare capacity, fewer', unshift, spare, 'a');
// CHECK-NEXT: spare capacity, fewer: 4 len=4 [a,1,2,3]
t('spare capacity, more', unshift, spare, 'b', 'c', 'd', 'e', 'f');
// CHECK-NEXT: spare capacity, more: 9 len=9 [b,c,d,e,f,a,1,2,3]
var many = [-1, -2];
unshift.apply(many, Array.from({length: 1000}, (_, i) => i));
print(many.length, many[0], many[999], many[1000], many[1001]);
// CHECK-NEXT: 1002 0 999 -1 -2

print('holes');
// CHECK-LABEL: holes
var holes = [, 1, , 3, , ];
t('first', shift, holes);
// CHECK-NEXT: first: undefined len=4 [1,<hole>,3,<hole>]
t('second', shift, holes);
// CHECK-NEXT: second: 1 len=3 [<hole>,3,<hole>]
t('third', shift, holes);
// CHECK-NEXT: third: undefined len=2 [3,<hole>]
t('fourth', shift, holes);
// CHECK-NEXT: fourth: 3 len=1 [<hole>]
t('last', shift, holes);
// CHECK-NEXT: last: undefined len=0 []
t('unshift', unshift, [, 1, , 3, , ], 'a', 'b');
// CHECK-NEXT: unshift: 7 len=7 [a,b,<hole>,1,<hole>,3,<hole>]
t('unshift only holes', unshift, [, , ], 'a', 'b', 'c');
// CHECK-NEXT: unshift only holes: 5 len=5 [a,b,c,<hole>,<hole>]
var raised = [1, 2];
raised.length = 4;
t('length raised, shift', shift, raised);
// CHECK-NEXT: length raised, shift: 1 len=3 [2,<hole>,<hole>]
t('length raised, unshift', unshift, raised, 'a');
// CHECK-NEXT: length raised, unshift: 4 len=4 [a,2,<hole>,<hole>]
var undef = [undefined, undefined];
t('undefined is not a hole', shift, undef);
// CHECK-NEXT: undefined is not a hole: undefined len=1 [undefined]

print('values');
// CHECK-LABEL: values
// Values must be moved exactly, including the ones that are boxed in some
// configurations.
var vals = [-0, NaN, 0.1, 2 ** 31, -(2 ** 40), 5e-324, 'str', null, true, 10n];
var q = vals.slice();
var same = true;
for (var i = 0; i < vals.length; i++) {
  same = same && Object.is(q.shift(), vals[i]);
}
print(same, q.length);
// CHECK-NEXT: true 0
for (var i = vals.length - 1; i >= 0; i--) q.unshift(vals[i]);
for (var i = 0; i < vals.length; i++) {
  same = same && Object.is(q[i], vals[i]);
}
print(same, q.length);
// CHECK-NEXT: true 10
var o1 = {}, sym = Symbol('s');
q = [o1, sym];
q.unshift(sym, o1);
print(q[0] === sym, q[1] === o1, q[2] === o1, q[3] === sym);
// CHECK-NEXT: true true true true
print(q.shift() === sym, q.shift() === o1, q.shift() === o1, q.length);
// CHECK-NEXT: true true true 1

print('array properties');
// CHECK-LABEL: array properties
var named = [1, 2, 3];
named.foo = 'bar';
t('named property, shift', shift, named);
// CHECK-NEXT: named property, shift: 1 len=2 [2,3]
t('named property, unshift', unshift, named, 'a');
// CHECK-NEXT: named property, unshift: 3 len=3 [a,2,3]
print(named.foo);
// CHECK-NEXT: bar
function readOnlyLength(arr) {
  return Object.defineProperty(arr, 'length', {writable: false});
}
t('read-only length, shift', shift, readOnlyLength([1, 2, 3]));
// CHECK-NEXT: read-only length, shift: EXC TypeError len=3 [2,3,<hole>]
t('read-only length, unshift', unshift, readOnlyLength([1, 2, 3]), 'a');
// CHECK-NEXT: read-only length, unshift: EXC TypeError len=3 [1,2,3]
t('read-only length, unshift none', unshift, readOnlyLength([1]));
// CHECK-NEXT: read-only length, unshift none: EXC TypeError len=1 [1]
t('read-only length, empty shift', shift, readOnlyLength([]));
// CHECK-NEXT: read-only length, empty shift: EXC TypeError len=0 []
t('frozen, shift', shift, Object.freeze([1, 2, 3]));
// CHECK-NEXT: frozen, shift: EXC TypeError len=3 [1,2,3]
t('frozen, unshift', unshift, Object.freeze([1, 2, 3]), 'a');
// CHECK-NEXT: frozen, unshift: EXC TypeError len=3 [1,2,3]
t('frozen, unshift none', unshift, Object.freeze([1, 2, 3]));
// CHECK-NEXT: frozen, unshift none: EXC TypeError len=3 [1,2,3]
t('frozen, empty shift', shift, Object.freeze([]));
// CHECK-NEXT: frozen, empty shift: EXC TypeError len=0 []
t('sealed, shift', shift, Object.seal([1, 2, 3]));
// CHECK-NEXT: sealed, shift: EXC TypeError len=3 [2,3,3]
t('sealed, unshift', unshift, Object.seal([1, 2, 3]), 'a');
// CHECK-NEXT: sealed, unshift: EXC TypeError len=3 [1,2,3]
t('non-extensible, shift', shift, Object.preventExtensions([1, 2, 3]));
// CHECK-NEXT: non-extensible, shift: 1 len=2 [2,3]
t('non-extensible, hole', shift, Object.preventExtensions([1, , 3]));
// CHECK-NEXT: non-extensible, hole: EXC TypeError len=3 [<hole>,<hole>,3]
t('non-extensible, unshift', unshift, Object.preventExtensions([1, 2]), 'a');
// CHECK-NEXT: non-extensible, unshift: EXC TypeError len=2 [1,2]
function withAccessor(arr, i) {
  return Object.defineProperty(arr, i, {
    get() { return 'G' + this.length; },
    set(v) { print('set', v); },
    configurable: true,
  });
}
t('accessor, shift', shift, withAccessor([1, 2, 3], 1));
// CHECK-NEXT: set 3
// CHECK-NEXT: accessor, shift: 1 len=2 [G3,G2]
t('accessor, shift first', shift, withAccessor([1, 2, 3], 0));
// CHECK-NEXT: set 2
// CHECK-NEXT: accessor, shift first: G3 len=2 [G2,3]
t('accessor, unshift', unshift, withAccessor([1, 2, 3], 1), 'a');
// CHECK-NEXT: set 1
// CHECK-NEXT: accessor, unshift: 4 len=4 [a,G4,G4,3]
var readOnly = Object.defineProperty([1, 2, 3], 1, {writable: false});
t('read-only element, shift', shift, readOnly);
// CHECK-NEXT: read-only element, shift: EXC TypeError len=3 [2,2,3]
t('read-only element, unshift', unshift, readOnly, 'a');
// CHECK-NEXT: read-only element, unshift: EXC TypeError len=4 [2,2,2,3]
// The storage of these does not start at index 0.
var late = [];
late[3] = 'x';
t('late start, shift', shift, late);
// CHECK-NEXT: late start, shift: undefined len=3 [<hole>,<hole>,x]
t('late start, unshift', unshift, late, 'a');
// CHECK-NEXT: late start, unshift: 4 len=4 [a,<hole>,<hole>,x]
t('late start, shift again', shift, late);
// CHECK-NEXT: late start, shift again: a len=3 [<hole>,<hole>,x]

print('generic');
// CHECK-LABEL: generic
t('array-like, shift', shift, {length: 3, 0: 'a', 2: 'c'});
// CHECK-NEXT: array-like, shift: a len=2 [<hole>,c]
t('array-like, unshift', unshift, {length: 3, 0: 'a', 2: 'c'}, 'x');
// CHECK-NEXT: array-like, unshift: 4 len=4 [x,a,<hole>,c]
t('no length, shift', shift, {length: undefined});
// CHECK-NEXT: no length, shift: undefined len=0 []
var tooLong = {length: 2 ** 53 - 1};
try { unshift.call(tooLong, 1); } catch (e) { print(e.name, 0 in tooLong); }
// CHECK-NEXT: TypeError false
(function () {
  t('arguments, shift', shift, arguments);
  t('arguments, unshift', unshift, arguments, 'a', 'b');
})(1, 2, 3);
// CHECK-NEXT: arguments, shift: 1 len=2 [2,3]
// CHECK-NEXT: arguments, unshift: 4 len=4 [a,b,2,3]
class MyArray extends Array {}
var mine = MyArray.from([1, 2, 3]);
t('subclass, shift', shift, mine);
// CHECK-NEXT: subclass, shift: 1 len=2 [2,3]
t('subclass, unshift', unshift, mine, 'a');
// CHECK-NEXT: subclass, unshift: 3 len=3 [a,2,3]
print(mine instanceof MyArray);
// CHECK-NEXT: true
var log = '';
var proxy = new Proxy([1, 2], {
  set(target, k, v) {
    log += 'set ' + k + ';';
    target[k] = v;
    return true;
  },
  deleteProperty(target, k) {
    log += 'delete ' + k + ';';
    return delete target[k];
  },
});
t('proxy, shift', shift, proxy);
// CHECK-NEXT: proxy, shift: 1 len=1 [2]
t('proxy, unshift', unshift, proxy, 'a');
// CHECK-NEXT: proxy, unshift: 2 len=2 [a,2]
print(log);
// CHECK-NEXT: set 0;delete 1;set length;set 1;set 0;set length;
var ownProto = [, 2, , 4];
Object.setPrototypeOf(ownProto, {2: 'P', __proto__: Array.prototype});
t('own prototype, shift', shift, ownProto);
// CHECK-NEXT: own prototype, shift: undefined len=3 [2,P,4]
var nullProto = Object.setPrototypeOf([1, , 3], null);
t('null prototype, shift', shift, nullProto);
// CHECK-NEXT: null prototype, shift: 1 len=2 [<hole>,3]
t('null prototype, unshift', unshift, nullProto, 'a');
// CHECK-NEXT: null prototype, unshift: 3 len=3 [a,<hole>,3]
t('undefined', () => shift.call(undefined), []);
// CHECK-NEXT: undefined: EXC TypeError len=0 []
t('null', () => unshift.call(null, 1), []);
// CHECK-NEXT: null: EXC TypeError len=0 []

print('gc');
// CHECK-LABEL: gc
// Move young objects and boxed numbers within an old array.
var queue = [];
for (var i = 0; i < 100; i++) queue.push({v: i});
gc();
var ok = true;
for (var i = 100; i < 1000; i++) {
  queue.push(i % 2 ? {v: i} : i + 0.5);
  var first = queue.shift();
  var n = i - 100;
  ok = ok && (n < 100 || n % 2 ? first.v === n : first === n + 0.5);
  if (i % 100 === 0) gc();
}
print(ok, queue.length);
// CHECK-NEXT: true 100
var stack = [];
for (var i = 0; i < 600; i++) {
  stack.unshift({v: i}, i + 0.5);
  if (i % 3 === 0) stack.pop();
  if (i % 100 === 0) gc();
}
gc();
for (var i = 599; i >= 200; i--) {
  ok = ok && stack.shift().v === i && stack.shift() === i + 0.5;
}
print(ok, stack.length);
// CHECK-NEXT: true 200

print('prototype chain');
// CHECK-LABEL: prototype chain
// Setting the length of Array.prototype to 0 removes its indexed storage again.
Array.prototype[1] = 'AP';
t('Array.prototype, shift', shift, [1, , 3]);
// CHECK-NEXT: Array.prototype, shift: 1 len=2 [AP,3]
t('Array.prototype, unshift', unshift, [1, , 3], 'a');
// CHECK-NEXT: Array.prototype, unshift: 4 len=4 [a,1,AP,3]
delete Array.prototype[1];
Array.prototype.length = 0;
t('deleted, shift', shift, [1, , 3]);
// CHECK-NEXT: deleted, shift: 1 len=2 [<hole>,3]
t('deleted, unshift', unshift, [1, , 3], 'a');
// CHECK-NEXT: deleted, unshift: 4 len=4 [a,1,<hole>,3]
Object.prototype[1] = 'OP';
t('Object.prototype, shift', shift, [1, , 3]);
// CHECK-NEXT: Object.prototype, shift: 1 len=2 [OP,3]
t('Object.prototype, unshift', unshift, [1, , 3], 'a');
// CHECK-NEXT: Object.prototype, unshift: 4 len=4 [a,1,OP,3]
delete Object.prototype[1];
Object.defineProperty(Array.prototype, 3, {
  get() { return 'G'; },
  set(v) { print('proto set', v); },
  configurable: true,
});
t('Array.prototype accessor, unshift', unshift, [1, 2, 3], 'a');
// CHECK-NEXT: proto set 3
// CHECK-NEXT: Array.prototype accessor, unshift: 4 len=4 [a,1,2,G]
t('Array.prototype accessor, shift', shift, [1, 2, 3, , 5]);
// CHECK-NEXT: proto set 5
// CHECK-NEXT: Array.prototype accessor, shift: 1 len=4 [2,3,G,G]
