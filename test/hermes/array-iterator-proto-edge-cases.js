/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O0 %s | %FileCheck --match-full-lines %s
// RUN: %shermes -exec %s | %FileCheck --match-full-lines %s

// for-of, array destructuring, array spread and the Set constructor iterate
// arrays by index, without creating an iterator. Check that changes to the
// objects of the iterator protocol are still observed. Also run by
// test/BCGen/HBC/Direct and test/jit.

var ArrayIterProto = Object.getPrototypeOf([][Symbol.iterator]());
var IterProto = Object.getPrototypeOf(ArrayIterProto);
var origNext = ArrayIterProto.next;
var nextDesc = Object.getOwnPropertyDescriptor(ArrayIterProto, 'next');
var done = {value: undefined, done: true};
var log = [];

// The code under test. Every function runs repeatedly, before and after each
// change, so that anything cached by one run is seen by the next.
function forOf(a) {
  var res = [];
  for (var x of a) res.push(x);
  return res.join();
}
function forOfBreak(a) {
  for (var x of a) break;
  return x;
}
function forOfReturn(a) {
  for (var x of a) return x;
}
function forOfThrow(a) {
  for (var x of a) throw new Error('body');
}
function forOfContinueOuter(a) {
  outer: for (var i = 0; i < 1; ++i) {
    for (var x of a) continue outer;
  }
  return x;
}
function forOfBody(a, f) {
  var res = [];
  for (var x of a) {
    res.push(x);
    if (f(x)) break;
  }
  return res.join();
}
function destruct(a) {
  var [x] = a;
  return x;
}
function destructNone(a) {
  var [] = a;
}
function destructPastEnd(a) {
  var [x, y, z] = a;
  return [x, y, z].join();
}
function destructRest(a) {
  var [x, ...rest] = a;
  return x + '|' + rest.join();
}
function destructSetter(a, f) {
  var o = { set p(v) { f(v); } };
  [o.p] = a;
}
function destructDefault(a, f) {
  var [x = f()] = a;
  return x;
}
function destructNested(a) {
  var [[x]] = a;
  return x;
}
function spread(a) {
  return [...a].join();
}
function spreadCall(a) {
  return (function () { return [].join.call(arguments); })(...a);
}
function newSet(a) {
  return Array.from(new Set(a)).join();
}

function attempt(f, a, g) {
  try {
    return f(a, g);
  } catch (e) {
    return e.name + ': ' + e.message;
  }
}
/// Print the result of calling f(a, g), and what it logged.
function show(label, f, a, g) {
  log = [];
  var res = attempt(f, a, g);
  print(label + ':', res, '[' + log.join() + ']');
}
/// Check that nothing is patched: the results are right and nothing is logged.
function checkPristine() {
  log = [];
  var res = [
    forOf([1, 2]), forOfBreak([1, 2]), forOfReturn([1, 2]),
    forOfContinueOuter([1, 2]), destruct([1, 2]), destructPastEnd([1, 2]),
    destructRest([1, 2, 3]), destructNested([[1], 2]),
    attempt(forOfThrow, [1])].join(' ');
  if (res !== '1,2 1 1 1 1 1,2, 1|2,3 1 Error: body' || log.length)
    throw new Error('NOT PRISTINE: ' + res + ' [' + log.join() + ']');
  checkLikeForOf(() => [1, 2]);
}
/// Check that array spread and the Set constructor give the same result as
/// for-of for the array that make() returns, or an exception of the same type,
/// and that they log the same.
function checkLikeForOf(make) {
  function run(f) {
    log = [];
    var res = attempt(f, make()).replace(/Error: .*/, 'Error');
    return res + ' [' + log.join() + ']';
  }
  var expected = run(forOf);
  [spread, spreadCall, newSet].forEach(function (f) {
    var res = run(f);
    if (res !== expected)
      throw new Error(f.name + ': ' + res + ', but forOf: ' + expected);
  });
}
function defineReturn(obj, name) {
  obj.return = function () { log.push(name); return {}; };
}
function patchedNext() {
  log.push('next');
  var res = origNext.call(this);
  return res.done ? done : {value: res.value * 10, done: false};
}

checkPristine();
checkPristine();

// `next` before the loop.
ArrayIterProto.next = patchedNext;
show('next assigned', forOf, [1, 2]);
// CHECK: next assigned: 10,20 [next,next,next]
show('next assigned, break', forOfBreak, [1, 2]);
// CHECK-NEXT: next assigned, break: 10 [next]
show('next assigned, pattern', destruct, [1, 2]);
// CHECK-NEXT: next assigned, pattern: 10 [next]
show('next assigned, past end', destructPastEnd, [1, 2]);
// CHECK-NEXT: next assigned, past end: 10,20, [next,next,next]
show('next assigned, rest', destructRest, [1, 2]);
// CHECK-NEXT: next assigned, rest: 10|20 [next,next,next]
show('next assigned, spread', spread, [1, 2]);
// CHECK-NEXT: next assigned, spread: 10,20 [next,next,next]
show('next assigned, spread in call', spreadCall, [1, 2]);
// CHECK-NEXT: next assigned, spread in call: 10,20 [next,next,next]
show('next assigned, Set', newSet, [1, 2]);
// CHECK-NEXT: next assigned, Set: 10,20 [next,next,next]
ArrayIterProto.next = origNext;
checkPristine();

ArrayIterProto.next = 1;
show('next not callable, empty pattern', destructNone, [1]);
// CHECK-NEXT: next not callable, empty pattern: undefined []
show('next not callable', forOf, [1]);
// CHECK-NEXT: next not callable: TypeError: 'next' method on iterator must be callable []
show('next not callable, empty array', destruct, []);
// CHECK-NEXT: next not callable, empty array: TypeError: 'next' method on iterator must be callable []
checkLikeForOf(() => []);
ArrayIterProto.next = origNext;
checkPristine();

Object.defineProperty(ArrayIterProto, 'next', {
  get: function () { log.push('get next'); return origNext; },
  configurable: true,
});
show('next getter', forOf, [1, 2]);
// CHECK-NEXT: next getter: 1,2 [get next]
show('next getter, pattern', destruct, [1, 2]);
// CHECK-NEXT: next getter, pattern: 1 [get next]
checkLikeForOf(() => [1, 2]);
Object.defineProperty(ArrayIterProto, 'next', nextDesc);
checkPristine();

Object.defineProperty(ArrayIterProto, 'next', {value: patchedNext});
show('next defined', forOf, [1]);
// CHECK-NEXT: next defined: 10 [next,next]
checkLikeForOf(() => [1, 2]);
Object.defineProperty(ArrayIterProto, 'next', nextDesc);
checkPristine();

// The object is a dictionary from here on.
delete ArrayIterProto.next;
show('next deleted', forOf, [1]);
// CHECK-NEXT: next deleted: TypeError: 'next' method on iterator must be callable []
checkLikeForOf(() => [1, 2]);
IterProto.next = patchedNext;
show('next inherited', forOf, [1]);
// CHECK-NEXT: next inherited: 10 [next,next]
checkLikeForOf(() => [1, 2]);
IterProto.next = origNext;
show('builtin next inherited', forOf, [1]);
// CHECK-NEXT: builtin next inherited: 1 []
checkLikeForOf(() => [1, 2]);
delete IterProto.next;
Object.defineProperty(ArrayIterProto, 'next', nextDesc);
checkPristine();
ArrayIterProto.next = patchedNext;
show('next assigned in dictionary', forOf, [1]);
// CHECK-NEXT: next assigned in dictionary: 10 [next,next]
checkLikeForOf(() => [1, 2]);
ArrayIterProto.next = origNext;
checkPristine();

// `next` during a loop: only loops which start later see it.
show('next during loop', forOfBody, [1, 2, 3], function (x) {
  ArrayIterProto.next = patchedNext;
  if (x === 2) log.push('inner ' + forOf([5]));
});
// CHECK-NEXT: next during loop: 1,2,3 [next,next,inner 50]
ArrayIterProto.next = origNext;
checkPristine();

show('next and return during loop', forOfBody, [1, 2, 3], function (x) {
  ArrayIterProto.next = function () { return {value: 42, done: false}; };
  ArrayIterProto.return = function () {
    log.push(this.next().value, origNext.call(this).value);
    return {};
  };
  return x === 2;
});
// CHECK-NEXT: next and return during loop: 1,2 [42,3]
ArrayIterProto.next = origNext;
delete ArrayIterProto.return;
checkPristine();

// Array spread and the Set constructor run JS only in getters of elements.
checkLikeForOf(function () {
  ArrayIterProto.next = origNext;
  return Object.defineProperty([1, , 3], 0, {
    get: function () {
      log.push('get 0');
      ArrayIterProto.next = patchedNext;
      this.push(4);
      return 1;
    },
  });
});
ArrayIterProto.next = origNext;
checkPristine();

// `return` on each object of the chain, for each kind of completion.
[[ArrayIterProto, 'A'], [IterProto, 'I'], [Object.prototype, 'O']].forEach(
  function (p) {
    defineReturn(p[0], p[1]);
    show(p[1] + ' break', forOfBreak, [1, 2]);
    show(p[1] + ' return', forOfReturn, [1, 2]);
    show(p[1] + ' throw', forOfThrow, [1, 2]);
    show(p[1] + ' continue outer', forOfContinueOuter, [1, 2]);
    show(p[1] + ' pattern', destruct, [1, 2]);
    show(p[1] + ' nested', destructNested, [[1, 2], 3]);
    // Complete iterations are not closed.
    show(p[1] + ' complete', forOf, [1, 2]);
    show(p[1] + ' past end', destructPastEnd, [1, 2]);
    show(p[1] + ' rest', destructRest, [1, 2]);
    delete p[0].return;
    checkPristine();
  });
// CHECK-NEXT: A break: 1 [A]
// CHECK-NEXT: A return: 1 [A]
// CHECK-NEXT: A throw: Error: body [A]
// CHECK-NEXT: A continue outer: 1 [A]
// CHECK-NEXT: A pattern: 1 [A]
// CHECK-NEXT: A nested: 1 [A,A]
// CHECK-NEXT: A complete: 1,2 []
// CHECK-NEXT: A past end: 1,2, []
// CHECK-NEXT: A rest: 1|2 []
// CHECK-NEXT: I break: 1 [I]
// CHECK-NEXT: I return: 1 [I]
// CHECK-NEXT: I throw: Error: body [I]
// CHECK-NEXT: I continue outer: 1 [I]
// CHECK-NEXT: I pattern: 1 [I]
// CHECK-NEXT: I nested: 1 [I,I]
// CHECK-NEXT: I complete: 1,2 []
// CHECK-NEXT: I past end: 1,2, []
// CHECK-NEXT: I rest: 1|2 []
// CHECK-NEXT: O break: 1 [O]
// CHECK-NEXT: O return: 1 [O]
// CHECK-NEXT: O throw: Error: body [O]
// CHECK-NEXT: O continue outer: 1 [O]
// CHECK-NEXT: O pattern: 1 [O]
// CHECK-NEXT: O nested: 1 [O,O]
// CHECK-NEXT: O complete: 1,2 []
// CHECK-NEXT: O past end: 1,2, []
// CHECK-NEXT: O rest: 1|2 []

// The other kinds of `return` on each object. A getter is called once, with the
// iterator as the receiver, and only if the iteration is not complete.
[[ArrayIterProto, 'A'], [IterProto, 'I'], [Object.prototype, 'O']].forEach(
  function (p) {
    function check(kind, value) {
      p[0].return = value;
      show(p[1] + ' ' + kind, forOfBreak, [1, 2]);
      show(p[1] + ' ' + kind + ', throw', forOfThrow, [1, 2]);
      delete p[0].return;
      checkPristine();
    }
    check('undefined', undefined);
    check('null', null);
    check('number', 1);
    Object.defineProperty(p[0], 'return', {
      get: function () {
        if (Object.getPrototypeOf(this) === ArrayIterProto) log.push('get');
        return function () { log.push('call'); return {}; };
      },
      configurable: true,
    });
    show(p[1] + ' getter', forOfBreak, [1, 2]);
    show(p[1] + ' getter, throw', forOfThrow, [1, 2]);
    show(p[1] + ' getter, pattern', destruct, [1, 2]);
    show(p[1] + ' getter, complete', forOf, [1, 2]);
    delete p[0].return;
    checkPristine();
  });
// CHECK-NEXT: A undefined: 1 []
// CHECK-NEXT: A undefined, throw: Error: body []
// CHECK-NEXT: A null: 1 []
// CHECK-NEXT: A null, throw: Error: body []
// CHECK-NEXT: A number: TypeError: {{.*}} []
// CHECK-NEXT: A number, throw: Error: body []
// CHECK-NEXT: A getter: 1 [get,call]
// CHECK-NEXT: A getter, throw: Error: body [get,call]
// CHECK-NEXT: A getter, pattern: 1 [get,call]
// CHECK-NEXT: A getter, complete: 1,2 []
// CHECK-NEXT: I undefined: 1 []
// CHECK-NEXT: I undefined, throw: Error: body []
// CHECK-NEXT: I null: 1 []
// CHECK-NEXT: I null, throw: Error: body []
// CHECK-NEXT: I number: TypeError: {{.*}} []
// CHECK-NEXT: I number, throw: Error: body []
// CHECK-NEXT: I getter: 1 [get,call]
// CHECK-NEXT: I getter, throw: Error: body [get,call]
// CHECK-NEXT: I getter, pattern: 1 [get,call]
// CHECK-NEXT: I getter, complete: 1,2 []
// CHECK-NEXT: O undefined: 1 []
// CHECK-NEXT: O undefined, throw: Error: body []
// CHECK-NEXT: O null: 1 []
// CHECK-NEXT: O null, throw: Error: body []
// CHECK-NEXT: O number: TypeError: {{.*}} []
// CHECK-NEXT: O number, throw: Error: body []
// CHECK-NEXT: O getter: 1 [get,call]
// CHECK-NEXT: O getter, throw: Error: body [get,call]
// CHECK-NEXT: O getter, pattern: 1 [get,call]
// CHECK-NEXT: O getter, complete: 1,2 []

// Every `return` that is found hides those further up, and the objects are
// dictionaries now, so properties are added in place.
defineReturn(Object.prototype, 'O');
show('O only', forOfBreak, [1]);
// CHECK-NEXT: O only: 1 [O]
defineReturn(IterProto, 'I');
show('I hides O', forOfBreak, [1]);
// CHECK-NEXT: I hides O: 1 [I]
ArrayIterProto.return = undefined;
show('undefined hides I', forOfBreak, [1]);
// CHECK-NEXT: undefined hides I: 1 []
ArrayIterProto.return = null;
show('null hides I', forOfBreak, [1]);
// CHECK-NEXT: null hides I: 1 []
defineReturn(ArrayIterProto, 'A');
show('A hides I', forOfBreak, [1]);
// CHECK-NEXT: A hides I: 1 [A]
delete ArrayIterProto.return;
delete IterProto.return;
delete Object.prototype.return;
checkPristine();

// Changes of an unrelated object which is a parent of others, before and after
// a change of `return` or `next`. They invalidate property caches. That must
// neither hide a change of the iterator objects nor be taken for one.
var parent = {};
function addTo(o) { o.added = 1; }
for (var i = 0; i < 3; ++i) addTo(Object.create(parent));
function touchParent() { parent.p = 1; delete parent.p; }
touchParent();
checkPristine();
defineReturn(IterProto, 'I');
touchParent();
show('unrelated change after', forOfBreak, [1]);
// CHECK-NEXT: unrelated change after: 1 [I]
touchParent();
show('unrelated change again', destruct, [1]);
// CHECK-NEXT: unrelated change again: 1 [I]
delete IterProto.return;
touchParent();
checkPristine();
ArrayIterProto.next = patchedNext;
touchParent();
show('unrelated change, next', destruct, [1]);
// CHECK-NEXT: unrelated change, next: 10 [next]
checkLikeForOf(() => [1, 2]);
ArrayIterProto.next = origNext;
touchParent();
checkPristine();

ArrayIterProto.return = function () { log.push('A'); return 1; };
show('return not an object', forOfBreak, [1]);
// CHECK-NEXT: return not an object: TypeError: iterator.return() did not return an object [A]
show('return not an object, throw', forOfThrow, [1]);
// CHECK-NEXT: return not an object, throw: Error: body [A]
ArrayIterProto.return = function () { throw new Error('return'); };
show('return throws', forOfBreak, [1]);
// CHECK-NEXT: return throws: Error: return []
show('return throws, throw', forOfThrow, [1]);
// CHECK-NEXT: return throws, throw: Error: body []
show('return throws, pattern', destruct, [1]);
// CHECK-NEXT: return throws, pattern: Error: return []
delete ArrayIterProto.return;
checkPristine();

// `this` is an iterator which continues where the loop stopped.
ArrayIterProto.return = function () {
  log.push(this[Symbol.toStringTag], this[Symbol.iterator]() === this);
  for (var r = this.next(); !r.done; r = this.next()) log.push(r.value);
  return {};
};
show('continue after 1', forOfBreak, [1, 2, 3]);
// CHECK-NEXT: continue after 1: 1 [Array Iterator,true,2,3]
show('continue after 2', forOfBody, [1, , 3, 4], function (x) {
  return x === undefined;
});
// CHECK-NEXT: continue after 2: 1, [Array Iterator,true,3,4]
show('continue after pattern', destruct, [1, 2]);
// CHECK-NEXT: continue after pattern: 1 [Array Iterator,true,2]
show('continue at end', forOfBreak, [1]);
// CHECK-NEXT: continue at end: 1 [Array Iterator,true]
var shared = [1];
show('array changed', forOfBody, shared, function (x) {
  shared.push(7, 8);
  return true;
});
// CHECK-NEXT: array changed: 1 [Array Iterator,true,7,8]
delete ArrayIterProto.return;
checkPristine();

// The empty pattern closes without calling next.
ArrayIterProto.return = function () {
  log.push('A' + this.next().value);
  return {};
};
show('empty pattern', destructNone, [1, 2]);
// CHECK-NEXT: empty pattern: undefined [A1]

// An iteration in which `next` fails is not closed.
var bad = [0];
Object.defineProperty(bad, 0, {
  get: function () { throw new Error('elem'); }
});
show('element throws', forOfBreak, bad);
// CHECK-NEXT: element throws: Error: elem []
show('element throws, pattern', destruct, bad);
// CHECK-NEXT: element throws, pattern: Error: elem []
delete ArrayIterProto.return;
checkPristine();

// `return` added while the iteration is running.
[ArrayIterProto, IterProto, Object.prototype].forEach(function (p) {
  show('added in body', forOfBody, [1, 2], function () {
    defineReturn(p, 'late');
    return true;
  });
  delete p.return;
  show('added and removed in body', forOfBody, [1, 2], function (x) {
    defineReturn(p, 'late');
    delete p.return;
    return true;
  });
  show('added in setter', destructSetter, [1, 2], function () {
    defineReturn(p, 'late');
  });
  delete p.return;
  show('added in default', destructDefault, [undefined, 2], function () {
    defineReturn(p, 'late');
    return 5;
  });
  delete p.return;
  checkPristine();
});
// CHECK-NEXT: added in body: 1 [late]
// CHECK-NEXT: added and removed in body: 1 []
// CHECK-NEXT: added in setter: undefined [late]
// CHECK-NEXT: added in default: 5 [late]
// CHECK-NEXT: added in body: 1 [late]
// CHECK-NEXT: added and removed in body: 1 []
// CHECK-NEXT: added in setter: undefined [late]
// CHECK-NEXT: added in default: 5 [late]
// CHECK-NEXT: added in body: 1 [late]
// CHECK-NEXT: added and removed in body: 1 []
// CHECK-NEXT: added in setter: undefined [late]
// CHECK-NEXT: added in default: 5 [late]

// `return` added while a generator is suspended in the iteration.
function* genForOf(a) {
  for (var x of a) yield x;
}
function* genPattern(a) {
  var [x = yield 'default'] = a;
  return x;
}
[genForOf, genPattern].forEach(function (g) {
  ['return', 'throw', 'next'].forEach(function (how) {
    var it = g([undefined, 2, 3]);
    it.next();
    ArrayIterProto.return = function () {
      log.push('A' + this.next().value);
      return {};
    };
    show(g.name + ' ' + how, function () {
      return JSON.stringify(it[how](new Error('gen')));
    });
    delete ArrayIterProto.return;
  });
});
// CHECK-NEXT: genForOf return: {"value":{},"done":true} [A2]
// CHECK-NEXT: genForOf throw: Error: gen [A2]
// CHECK-NEXT: genForOf next: {"value":2,"done":false} []
// CHECK-NEXT: genPattern return: {"value":{},"done":true} [A2]
// CHECK-NEXT: genPattern throw: Error: gen [A2]
// CHECK-NEXT: genPattern next: {"value":{},"done":true} [A2]
checkPristine();

// A different prototype chain.
var mid = Object.create(IterProto);
Object.setPrototypeOf(ArrayIterProto, mid);
checkPristine();
defineReturn(mid, 'M');
show('new prototype', forOfBreak, [1]);
// CHECK-NEXT: new prototype: 1 [M]
delete mid.return;
checkPristine();
Object.setPrototypeOf(mid, {return: function () { log.push('N'); return {}; }});
show('new grandparent', forOfBreak, [1]);
// CHECK-NEXT: new grandparent: 1 [N]
// A dictionary before it is in the chain.
var dict = {foo: 1};
delete dict.foo;
Object.setPrototypeOf(ArrayIterProto, dict);
checkPristine();
defineReturn(dict, 'D');
show('dictionary prototype', forOfBreak, [1]);
// CHECK-NEXT: dictionary prototype: 1 [D]
// A function, which defines its properties lazily.
var fun = function () {};
Object.setPrototypeOf(ArrayIterProto, fun);
checkPristine();
defineReturn(fun, 'F');
show('function prototype', forOfBreak, [1]);
// CHECK-NEXT: function prototype: 1 [F]
Object.setPrototypeOf(ArrayIterProto, null);
checkPristine();
Object.setPrototypeOf(ArrayIterProto, new Proxy(IterProto, {
  get: function (t, k, r) {
    if (Object.getPrototypeOf(r) !== ArrayIterProto) log.push('bad receiver');
    log.push('trap ' + typeof k + ' ' + String(k));
    return t[k];
  },
  has: function (t, k) { log.push('trap has ' + String(k)); return k in t; },
}));
show('Proxy prototype', forOfBreak, [1]);
// CHECK-NEXT: Proxy prototype: 1 [trap string return]
show('Proxy prototype, complete', forOf, [1, 2]);
// CHECK-NEXT: Proxy prototype, complete: 1,2 []
defineReturn(IterProto, 'I');
show('Proxy prototype, return', destruct, [1]);
// CHECK-NEXT: Proxy prototype, return: 1 [trap string return,I]
delete IterProto.return;
Object.setPrototypeOf(ArrayIterProto, IterProto);
checkPristine();

// [Symbol.iterator] of the array.
function twice() {
  log.push('iterator');
  var res = [];
  for (var i = 0; i < this.length; ++i) res.push(this[i] * 2);
  return res.values();
}
var origIterator = Array.prototype[Symbol.iterator];
Array.prototype[Symbol.iterator] = twice;
show('Array.prototype', forOf, [1, 2]);
// CHECK-NEXT: Array.prototype: 2,4 [iterator]
show('Array.prototype, named property', forOf, Object.assign([1, 2], {foo: 1}));
// CHECK-NEXT: Array.prototype, named property: 2,4 [iterator]
checkLikeForOf(() => [1, 2]);
Array.prototype[Symbol.iterator] = origIterator;
checkPristine();
Object.defineProperty(Array.prototype, Symbol.iterator, {
  get: function () { log.push('get iterator'); return origIterator; },
  configurable: true,
});
show('Array.prototype getter', forOf, [1, 2]);
// CHECK-NEXT: Array.prototype getter: 1,2 [get iterator]
checkLikeForOf(() => [1, 2]);
ArrayIterProto.next = patchedNext;
checkLikeForOf(() => [1, 2]);
ArrayIterProto.next = origNext;
delete Array.prototype[Symbol.iterator];
show('Array.prototype deleted', forOfBreak, [1]);
// CHECK-NEXT: Array.prototype deleted: TypeError: {{.*}} []
// Another property takes the place of the deleted one.
Array.prototype.decoy = origIterator;
Object.defineProperty(Array.prototype, Symbol.iterator, {
  value: twice, writable: true, configurable: true,
});
show('Array.prototype redefined', forOf, [1, 2]);
// CHECK-NEXT: Array.prototype redefined: 2,4 [iterator]
delete Array.prototype.decoy;
Array.prototype[Symbol.iterator] = origIterator;
checkPristine();

function withProps(a, props) { return Object.assign(a, props); }
function withProto(a, p) { Object.setPrototypeOf(a, p); return a; }
class Sub extends Array {}
class SubIter extends Array {}
SubIter.prototype[Symbol.iterator] = twice;
class SubSame extends Array {}
SubSame.prototype[Symbol.iterator] = origIterator;
var arrays = [
  ['named property', () => withProps([1, 2], {foo: 1})],
  ['own iterator', () => withProps([1, 2], {[Symbol.iterator]: twice})],
  ['own builtin iterator',
   () => withProps([1, 2], {[Symbol.iterator]: origIterator})],
  ['own iterator getter',
   () => Object.defineProperty([1, 2], Symbol.iterator, {
     get() { log.push('get iterator'); return origIterator; }})],
  // The iterator method is the one that the getter returned.
  ['own iterator getter, once',
   () => Object.defineProperty([1, 2], Symbol.iterator, {
     get() {
       log.push('get iterator');
       delete this[Symbol.iterator];
       return twice;
     },
     configurable: true})],
  ['subclass', () => Sub.of(1, 2)],
  ['subclass with iterator', () => SubIter.of(1, 2)],
  ['subclass with builtin iterator', () => SubSame.of(1, 2)],
  ['null prototype', () => withProto([1, 2], null)],
  ['Object prototype', () => withProto([1, 2], Object.prototype)],
  ['Proxy prototype', () => withProto([1, 2], new Proxy(Array.prototype, {
    get(t, k, r) {
      log.push('trap ' + String(k));
      return k === Symbol.iterator ? twice : Reflect.get(t, k, r);
    }}))],
];
for (var i = 0; i < arrays.length; ++i) {
  show(arrays[i][0], forOf, arrays[i][1]());
  checkLikeForOf(arrays[i][1]);
  ArrayIterProto.next = patchedNext;
  show('  next', forOfBreak, arrays[i][1]());
  checkLikeForOf(arrays[i][1]);
  ArrayIterProto.next = origNext;
  defineReturn(IterProto, 'I');
  show('  return', forOfBreak, arrays[i][1]());
  checkLikeForOf(arrays[i][1]);
  delete IterProto.return;
}
// CHECK-NEXT: named property: 1,2 []
// CHECK-NEXT:   next: 10 [next]
// CHECK-NEXT:   return: 1 [I]
// CHECK-NEXT: own iterator: 2,4 [iterator]
// CHECK-NEXT:   next: 20 [iterator,next]
// CHECK-NEXT:   return: 2 [iterator,I]
// CHECK-NEXT: own builtin iterator: 1,2 []
// CHECK-NEXT:   next: 10 [next]
// CHECK-NEXT:   return: 1 [I]
// CHECK-NEXT: own iterator getter: 1,2 [get iterator]
// CHECK-NEXT:   next: 10 [get iterator,next]
// CHECK-NEXT:   return: 1 [get iterator,I]
// CHECK-NEXT: own iterator getter, once: 2,4 [get iterator,iterator]
// CHECK-NEXT:   next: 20 [get iterator,iterator,next]
// CHECK-NEXT:   return: 2 [get iterator,iterator,I]
// CHECK-NEXT: subclass: 1,2 []
// CHECK-NEXT:   next: 10 [next]
// CHECK-NEXT:   return: 1 [I]
// CHECK-NEXT: subclass with iterator: 2,4 [iterator]
// CHECK-NEXT:   next: 20 [iterator,next]
// CHECK-NEXT:   return: 2 [iterator,I]
// CHECK-NEXT: subclass with builtin iterator: 1,2 []
// CHECK-NEXT:   next: 10 [next]
// CHECK-NEXT:   return: 1 [I]
// CHECK-NEXT: null prototype: TypeError: {{.*}} []
// CHECK-NEXT:   next: TypeError: {{.*}} []
// CHECK-NEXT:   return: TypeError: {{.*}} []
// CHECK-NEXT: Object prototype: TypeError: {{.*}} []
// CHECK-NEXT:   next: TypeError: {{.*}} []
// CHECK-NEXT:   return: TypeError: {{.*}} []
// CHECK-NEXT: Proxy prototype: 2,4 [trap Symbol(Symbol.iterator),iterator]
// CHECK-NEXT:   next: 20 [trap Symbol(Symbol.iterator),iterator,next]
// CHECK-NEXT:   return: 2 [trap Symbol(Symbol.iterator),iterator,I]
checkPristine();

// Builtins which are written in JS are not affected. The second input overflows
// and takes a different path.
[[1, 1e10, 1e20, 0.1], [Number.MAX_VALUE, Number.MAX_VALUE / 2]].forEach(
  function (numbers) {
    var input = new Set(numbers);
    ArrayIterProto.next = patchedNext;
    defineReturn(ArrayIterProto, 'A');
    show('sumPrecise', function () { return Math.sumPrecise(input); });
    ArrayIterProto.next = origNext;
    delete ArrayIterProto.return;
  });
// CHECK-NEXT: sumPrecise: 100000000010000000000 []
// CHECK-NEXT: sumPrecise: Infinity []
checkPristine();
print('end');
// CHECK-NEXT: end
