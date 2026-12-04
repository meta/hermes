/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -emit-binary -out %t.hbc %s && %hermes %t.hbc | %FileCheck --match-full-lines %s

// JSObject::getOwnPropertyKeys() has a fast path for an object whose own
// keys are the named properties of its hidden class, none of them
// index-like. These are the objects on both sides of that condition: the
// results must not depend on which path produced them.

// Arrays print as <...>: FileCheck reads "[[" as a variable.
function show(name, v) {
  print(name, JSON.stringify(v).replace(/\[/g, '<').replace(/\]/g, '>'));
}

function all(name, o) {
  show(name + ' keys', Object.keys(o));
  show(name + ' names', Object.getOwnPropertyNames(o));
  show(name + ' values', Object.values(o));
  show(name + ' entries', Object.entries(o));
  show(
    name + ' ownKeys',
    Reflect.ownKeys(o).map(function (k) {
      return typeof k === 'symbol' ? k.toString() : k;
    }),
  );
  var forIn = [];
  for (var k in o) forIn.push(k);
  show(name + ' for-in', forIn);
}

print('start');
// CHECK-LABEL:start

// The fast path proper.
all('plain', {a: 1, b: 'two', c: null});
// CHECK-NEXT:plain keys <"a","b","c">
// CHECK-NEXT:plain names <"a","b","c">
// CHECK-NEXT:plain values <1,"two",null>
// CHECK-NEXT:plain entries <<"a",1>,<"b","two">,<"c",null>>
// CHECK-NEXT:plain ownKeys <"a","b","c">
// CHECK-NEXT:plain for-in <"a","b","c">

all('empty', {});
// CHECK-NEXT:empty keys <>
// CHECK-NEXT:empty names <>
// CHECK-NEXT:empty values <>
// CHECK-NEXT:empty entries <>
// CHECK-NEXT:empty ownKeys <>
// CHECK-NEXT:empty for-in <>

// More properties than the direct slots hold.
var many = {};
for (var i = 0; i < 20; ++i) many['p' + i] = i;
show('many keys', Object.keys(many));
// CHECK-NEXT:many keys <"p0","p1","p2","p3","p4","p5","p6","p7","p8","p9","p10","p11","p12","p13","p14","p15","p16","p17","p18","p19">

// A property that is not enumerable is in the class and not in the keys,
// so the array comes out shorter than the class.
var hidden = {a: 1, b: 2, c: 3};
Object.defineProperty(hidden, 'b', {enumerable: false});
Object.defineProperty(hidden, 'z', {value: 26, enumerable: false});
all('hidden', hidden);
// CHECK-NEXT:hidden keys <"a","c">
// CHECK-NEXT:hidden names <"a","b","c","z">
// CHECK-NEXT:hidden values <1,3>
// CHECK-NEXT:hidden entries <<"a",1>,<"c",3>>
// CHECK-NEXT:hidden ownKeys <"a","b","c","z">
// CHECK-NEXT:hidden for-in <"a","c">

// Symbol keys are in the class too.
var sym = {a: 1};
sym[Symbol('s')] = 2;
sym.b = 3;
all('sym', sym);
// CHECK-NEXT:sym keys <"a","b">
// CHECK-NEXT:sym names <"a","b">
// CHECK-NEXT:sym values <1,3>
// CHECK-NEXT:sym entries <<"a",1>,<"b",3>>
// CHECK-NEXT:sym ownKeys <"a","b","Symbol(s)">
// CHECK-NEXT:sym for-in <"a","b">

// Accessors, and a getter that changes the object while its entries are
// collected.
var acc = {
  a: 1,
  get b() {
    delete this.c;
    return 2;
  },
  c: 3,
};
show('acc keys', Object.keys(acc));
show('acc entries', Object.entries(acc));
show('acc keys after', Object.keys(acc));
// CHECK-NEXT:acc keys <"a","b","c">
// CHECK-NEXT:acc entries <<"a",1>,<"b",2>>
// CHECK-NEXT:acc keys after <"a","b">

// Index-like names come first, in numeric order: not the fast path.
all('indexlike', {b: 1, 10: 'ten', a: 2, 2: 'two'});
// CHECK-NEXT:indexlike keys <"2","10","b","a">
// CHECK-NEXT:indexlike names <"2","10","b","a">
// CHECK-NEXT:indexlike values <"two","ten",1,2>
// CHECK-NEXT:indexlike entries <<"2","two">,<"10","ten">,<"b",1>,<"a",2>>
// CHECK-NEXT:indexlike ownKeys <"2","10","b","a">
// CHECK-NEXT:indexlike for-in <"2","10","b","a">

// An index-like name that was deleted leaves the class marked.
var wasIndex = {a: 1, 5: 'five', b: 2};
delete wasIndex[5];
show('wasIndex keys', Object.keys(wasIndex));
// CHECK-NEXT:wasIndex keys <"a","b">

// Indexed storage.
var arr = ['x', 'y'];
arr.extra = 1;
all('array', arr);
// CHECK-NEXT:array keys <"0","1","extra">
// CHECK-NEXT:array names <"0","1","length","extra">
// CHECK-NEXT:array values <"x","y",1>
// CHECK-NEXT:array entries <<"0","x">,<"1","y">,<"extra",1>>
// CHECK-NEXT:array ownKeys <"0","1","length","extra">
// CHECK-NEXT:array for-in <"0","1","extra">

show('empty array keys', Object.keys([]));
show('empty array names', Object.getOwnPropertyNames([]));
// CHECK-NEXT:empty array keys <>
// CHECK-NEXT:empty array names <"length">

show('string keys', Object.keys(new String('ab')));
show('string names', Object.getOwnPropertyNames(new String('ab')));
// CHECK-NEXT:string keys <"0","1">
// CHECK-NEXT:string names <"0","1","length">

(function () {
  show('arguments keys', Object.keys(arguments));
})(7, 8);
// CHECK-NEXT:arguments keys <"0","1">

show('typed keys', Object.keys(new Uint8Array(2)));
// CHECK-NEXT:typed keys <"0","1">

// Dictionary mode.
var dict = {};
for (var i = 0; i < 300; ++i) dict['k' + i] = i;
for (var i = 0; i < 297; ++i) delete dict['k' + i];
dict.last = true;
all('dict', dict);
// CHECK-NEXT:dict keys <"k297","k298","k299","last">
// CHECK-NEXT:dict names <"k297","k298","k299","last">
// CHECK-NEXT:dict values <297,298,299,true>
// CHECK-NEXT:dict entries <<"k297",297>,<"k298",298>,<"k299",299>,<"last",true>>
// CHECK-NEXT:dict ownKeys <"k297","k298","k299","last">
// CHECK-NEXT:dict for-in <"k297","k298","k299","last">

// A function's properties are created lazily.
function fn(a, b) {}
fn.own = 1;
show('fn keys', Object.keys(fn));
show('fn names', Object.getOwnPropertyNames(fn).sort());
// CHECK-NEXT:fn keys <"own">
// CHECK-NEXT:fn names <"length","name","own","prototype">

// Instances and their prototypes.
function Ctor() {
  this.x = 1;
  this.y = 2;
}
Ctor.prototype.m = function () {};
var inst = new Ctor();
all('inst', inst);
// CHECK-NEXT:inst keys <"x","y">
// CHECK-NEXT:inst names <"x","y">
// CHECK-NEXT:inst values <1,2>
// CHECK-NEXT:inst entries <<"x",1>,<"y",2>>
// CHECK-NEXT:inst ownKeys <"x","y">
// CHECK-NEXT:inst for-in <"x","y","m">

show('null-proto keys', Object.keys(Object.create(null, {a: {value: 1, enumerable: true}})));
// CHECK-NEXT:null-proto keys <"a">

// Frozen and sealed objects keep their keys.
show('frozen keys', Object.keys(Object.freeze({a: 1, b: 2})));
show('sealed names', Object.getOwnPropertyNames(Object.seal({a: 1, b: 2})));
// CHECK-NEXT:frozen keys <"a","b">
// CHECK-NEXT:sealed names <"a","b">

// A proxy goes through its traps.
var proxy = new Proxy(
  {a: 1, b: 2},
  {
    ownKeys: function (t) {
      return ['b', 'a'];
    },
  },
);
show('proxy keys', Object.keys(proxy));
// CHECK-NEXT:proxy keys <"b","a">

// Each call returns a new array of the object's own.
var src = {a: 1, b: 2};
var k1 = Object.keys(src);
k1.push('c');
k1[0] = 'changed';
var k2 = Object.keys(src);
show('independent', [k1, k2, k1 === k2, k2.length]);
// CHECK-NEXT:independent <<"changed","b","c">,<"a","b">,false,2>

// The result is an ordinary array.
var k3 = Object.keys({a: 1, b: 2, c: 3});
k3.length = 1;
k3[5] = 'f';
show('ordinary', [k3, k3.length, Array.isArray(k3)]);
// CHECK-NEXT:ordinary <<"a",null,null,null,null,"f">,6,true>

// Many calls on one shape, with garbage in between.
var total = 0;
for (var i = 0; i < 20000; ++i) {
  var o = {a: i, b: [i], c: 'c' + i};
  var ks = Object.keys(o);
  if (ks.length !== 3 || ks[0] !== 'a' || ks[1] !== 'b' || ks[2] !== 'c')
    throw new Error('bad keys at ' + i);
  total += ks.length;
}
print('total', total);
// CHECK-NEXT:total 60000
