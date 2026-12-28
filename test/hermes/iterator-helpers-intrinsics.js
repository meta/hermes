/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Each RUN line runs one case in a fresh runtime. A case replaces one
// built-in with a function that throws, or plants a property on
// Object.prototype, before any iterator helper runs, and then uses the
// helpers. The helpers must work as if nothing was replaced and no
// replacement may run: the internal JS reads every built-in it needs while
// it boots, calls functions without going through Function.prototype.call
// or Reflect.apply, and keeps its state in private fields.
//
// The last case checks that booting and calling a helper leave the legacy
// RegExp statics alone.
// RUN: echo "var CASE = 'reflect-apply';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REFLECT-APPLY %s
// RUN: echo "var CASE = 'function-call';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=FUNCTION-CALL %s
// RUN: echo "var CASE = 'regexp-replace';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REGEXP-REPLACE %s
// RUN: echo "var CASE = 'regexp-exec';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REGEXP-EXEC %s
// RUN: echo "var CASE = 'string-indexof';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=STRING-INDEXOF %s
// RUN: echo "var CASE = 'weakmap-get';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-GET %s
// RUN: echo "var CASE = 'weakmap-set';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-SET %s
// RUN: echo "var CASE = 'weakmap-ctor';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-CTOR %s
// RUN: echo "var CASE = 'is-prototype-of';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=IS-PROTOTYPE-OF %s
// RUN: echo "var CASE = 'is-extensible';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=IS-EXTENSIBLE %s
// RUN: echo "var CASE = 'define-property';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=DEFINE-PROPERTY %s
// RUN: echo "var CASE = 'get-own-property-descriptor';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=GET-OWN-PROPERTY-DESCRIPTOR %s
// RUN: echo "var CASE = 'math-trunc';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=MATH-TRUNC %s
// RUN: echo "var CASE = 'type-error';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=TYPE-ERROR %s
// RUN: echo "var CASE = 'range-error';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=RANGE-ERROR %s
// RUN: echo "var CASE = 'descriptor-prototype';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=DESCRIPTOR-PROTOTYPE %s
// RUN: echo "var CASE = 'result-setters';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=RESULT-SETTERS %s
// RUN: echo "var CASE = 'regexp-statics';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REGEXP-STATICS %s

function main(CASE) {
  'use strict';
  var ran = [];
  function thrower(name) {
    return function () {
      ran.push(name);
      throw new Error(name + ' replacement ran');
    };
  }
  function report(f) {
    var r;
    try {
      r = JSON.stringify(f());
    } catch (e) {
      r = 'threw ' + e.name + ': ' + e.message;
    }
    print(CASE + ': ' + r);
    print('ran: ' + (ran.length ? ran.join(',') : 'none'));
  }
  function mapToArray() {
    return [1, 2, 3]
      .values()
      .map(function (x) {
        return x * 2;
      })
      .toArray();
  }
  function closeCounter() {
    return {
      __proto__: Iterator.prototype,
      closed: 0,
      next: function () {
        return {done: true};
      },
      return: function () {
        ++this.closed;
        return {};
      },
    };
  }
  // Assigning "constructor" on an object that inherits it from
  // Iterator.prototype runs the accessor's setter, which reads the own
  // property and then defines it.
  function setConstructor() {
    var o = {__proto__: Iterator.prototype};
    o.constructor = 5;
    var d = Object.getOwnPropertyDescriptor(o, 'constructor');
    return [d.value, d.writable, d.enumerable, d.configurable];
  }

  switch (CASE) {
    // Calling next() of the underlying iterator and the callbacks.
    case 'reflect-apply':
      Reflect.apply = thrower('Reflect.apply');
      report(mapToArray);
      break;
    case 'function-call':
      Function.prototype.call = thrower('Function.prototype.call');
      Function.prototype.apply = thrower('Function.prototype.apply');
      Function.prototype.bind = thrower('Function.prototype.bind');
      report(function () {
        var i = 0;
        var plain = {
          next: function () {
            return {value: ++i, done: i > 2};
          },
        };
        return [mapToArray(), Iterator.from(plain).toArray()];
      });
      break;
    // String and RegExp methods are not used.
    case 'regexp-replace':
      RegExp.prototype[Symbol.replace] = thrower('RegExp.prototype[@@replace]');
      report(mapToArray);
      break;
    case 'regexp-exec':
      RegExp.prototype.exec = thrower('RegExp.prototype.exec');
      report(mapToArray);
      break;
    case 'string-indexof':
      String.prototype.indexOf = thrower('String.prototype.indexOf');
      report(setConstructor);
      break;

    // Internal slots are private fields, not WeakMap entries.
    case 'weakmap-get':
      WeakMap.prototype.get = thrower('WeakMap.prototype.get');
      report(mapToArray);
      break;
    case 'weakmap-set':
      WeakMap.prototype.set = thrower('WeakMap.prototype.set');
      report(mapToArray);
      break;
    case 'weakmap-ctor':
      globalThis.WeakMap = thrower('WeakMap');
      report(mapToArray);
      break;
    // Iterator.from tests whether its argument inherits from
    // Iterator.prototype.
    case 'is-prototype-of':
      Object.prototype.isPrototypeOf = thrower(
        'Object.prototype.isPrototypeOf',
      );
      report(function () {
        class Sub extends Iterator {}
        var s = new Sub();
        var it = [1].values();
        return [
          s instanceof Iterator,
          s.constructor === Sub,
          Iterator.from(it) === it,
          Iterator.from({next: function () {}}) instanceof Iterator,
        ];
      });
      break;
    case 'is-extensible':
      Object.isExtensible = thrower('Object.isExtensible');
      report(setConstructor);
      break;
    case 'define-property':
      Object.defineProperty = thrower('Object.defineProperty');
      report(setConstructor);
      break;
    case 'get-own-property-descriptor':
      Object.getOwnPropertyDescriptor = thrower(
        'Object.getOwnPropertyDescriptor',
      );
      report(function () {
        var o = {__proto__: Iterator.prototype};
        o.constructor = 5;
        return [o.constructor, Object.keys(o)];
      });
      break;
    // take and drop truncate their limit.
    case 'math-trunc':
      Math.trunc = thrower('Math.trunc');
      report(function () {
        return [
          [1, 2, 3].values().take(2.5).toArray(),
          [1, 2, 3].values().drop(1.5).toArray(),
        ];
      });
      break;
    // The helpers throw the original TypeError and RangeError. The iterator
    // counts its return() calls: a helper that rejects its argument closes
    // the iterator once, which shows that the error is the helper's.
    case 'type-error': {
      var TypeErrorCtor = TypeError;
      globalThis.TypeError = thrower('TypeError');
      report(function () {
        var it = closeCounter();
        try {
          it.map(1);
        } catch (e) {
          return [e.name, e.constructor === TypeErrorCtor, it.closed];
        }
      });
      break;
    }
    case 'range-error': {
      var RangeErrorCtor = RangeError;
      globalThis.RangeError = thrower('RangeError');
      report(function () {
        var it = closeCounter();
        try {
          it.take(-1);
        } catch (e) {
          return [e.name, e.constructor === RangeErrorCtor, it.closed];
        }
      });
      break;
    }
    // A "get" on Object.prototype must not turn the data descriptor that
    // the "constructor" setter defines into an invalid one.
    case 'descriptor-prototype':
      Object.prototype.get = function () {
        ran.push('Object.prototype.get');
      };
      report(setConstructor);
      delete Object.prototype.get;
      break;
    // The helpers create their result objects without running setters
    // inherited from Object.prototype.
    case 'result-setters':
      // The descriptors have no prototype, or the second one would inherit
      // the "value" accessor that the first call defines.
      Object.defineProperty(Object.prototype, 'value', {
        __proto__: null,
        set: thrower('value setter'),
        configurable: true,
      });
      Object.defineProperty(Object.prototype, 'done', {
        __proto__: null,
        set: thrower('done setter'),
        configurable: true,
      });
      report(function () {
        var it = [7].values().map(function (x) {
          return x;
        });
        var a = it.next();
        var b = it.next();
        return [a.value, a.done, 'value' in b, b.done, Object.keys(b)];
      });
      break;

    case 'regexp-statics':
      print(
        CASE +
          ' at start: ' +
          JSON.stringify([
            RegExp.lastMatch,
            RegExp.input,
            RegExp.leftContext,
            RegExp.rightContext,
          ]),
      );
      /sentinel/.test('sentinel');
      [].values().toArray();
      print(CASE + ': ' + RegExp.lastMatch);
      break;

    default:
      print('unknown case ' + CASE);
  }
}

main(CASE);

// REFLECT-APPLY: reflect-apply: [2,4,6]
// REFLECT-APPLY-NEXT: ran: none

// FUNCTION-CALL: function-call: {{\[\[}}2,4,6],[1,2]]
// FUNCTION-CALL-NEXT: ran: none

// REGEXP-REPLACE: regexp-replace: [2,4,6]
// REGEXP-REPLACE-NEXT: ran: none

// REGEXP-EXEC: regexp-exec: [2,4,6]
// REGEXP-EXEC-NEXT: ran: none

// STRING-INDEXOF: string-indexof: [5,true,true,true]
// STRING-INDEXOF-NEXT: ran: none

// WEAKMAP-GET: weakmap-get: [2,4,6]
// WEAKMAP-GET-NEXT: ran: none

// WEAKMAP-SET: weakmap-set: [2,4,6]
// WEAKMAP-SET-NEXT: ran: none

// WEAKMAP-CTOR: weakmap-ctor: [2,4,6]
// WEAKMAP-CTOR-NEXT: ran: none

// IS-PROTOTYPE-OF: is-prototype-of: [true,true,true,true]
// IS-PROTOTYPE-OF-NEXT: ran: none

// IS-EXTENSIBLE: is-extensible: [5,true,true,true]
// IS-EXTENSIBLE-NEXT: ran: none

// DEFINE-PROPERTY: define-property: [5,true,true,true]
// DEFINE-PROPERTY-NEXT: ran: none

// GET-OWN-PROPERTY-DESCRIPTOR: get-own-property-descriptor: [5,["constructor"]]
// GET-OWN-PROPERTY-DESCRIPTOR-NEXT: ran: none

// MATH-TRUNC: math-trunc: {{\[\[}}1,2],[2,3]]
// MATH-TRUNC-NEXT: ran: none

// TYPE-ERROR: type-error: ["TypeError",true,1]
// TYPE-ERROR-NEXT: ran: none

// RANGE-ERROR: range-error: ["RangeError",true,1]
// RANGE-ERROR-NEXT: ran: none

// DESCRIPTOR-PROTOTYPE: descriptor-prototype: [5,true,true,true]
// DESCRIPTOR-PROTOTYPE-NEXT: ran: none

// RESULT-SETTERS: result-setters: [7,false,true,true,["value","done"]]
// RESULT-SETTERS-NEXT: ran: none

// REGEXP-STATICS: regexp-statics at start: ["","","",""]
// REGEXP-STATICS-NEXT: regexp-statics: sentinel
