/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Each RUN line runs one case in a fresh runtime. The case replaces one
// built-in with a throwing function before any iterator helper runs, then
// uses a helper whose path invokes that built-in. The helpers must use the
// value the internal JS captured at boot, so no throwing function runs.
//
// Capture-timing cases: GetIntrinsic and callBound used to resolve these on
// first use (Reflect.apply) or look them up on every call (the rest), after
// user code could have replaced them, so they failed before the intrinsics
// were captured at boot.
// RUN: echo "var CASE = 'reflect-apply';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REFLECT-APPLY %s
// RUN: echo "var CASE = 'regexp-replace';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REGEXP-REPLACE %s
// RUN: echo "var CASE = 'regexp-exec';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=REGEXP-EXEC %s
// RUN: echo "var CASE = 'string-indexof';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=STRING-INDEXOF %s
//
// Preservation cases: these were already captured at boot and pass both
// before and after.
// RUN: echo "var CASE = 'weakmap-get';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-GET %s
// RUN: echo "var CASE = 'weakmap-set';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-SET %s
// RUN: echo "var CASE = 'weakmap-ctor';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=WEAKMAP-CTOR %s
// RUN: echo "var CASE = 'is-prototype-of';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=IS-PROTOTYPE-OF %s
// RUN: echo "var CASE = 'is-extensible';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=IS-EXTENSIBLE %s
// RUN: echo "var CASE = 'define-property';" | cat - %s | %hermes -O -Xes6-block-scoping - | %FileCheck --match-full-lines --check-prefix=DEFINE-PROPERTY %s
//
// The internal JS and a helper call leave the legacy RegExp statics alone.
// GetIntrinsic's path parser used to run regexes, at boot and in helper
// calls, which overwrote RegExp.lastMatch and the other statics.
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
  // Assigning Iterator.prototype's constructor through an object that
  // inherits it runs SetterThatIgnoresPrototypeProperties, which defines the
  // property with CreateDataPropertyOrThrow (OrdinaryDefineOwnProperty,
  // IsExtensible, DefineOwnProperty).
  function setConstructor() {
    var o = {__proto__: Iterator.prototype};
    o.constructor = 5;
    var d = Object.getOwnPropertyDescriptor(o, 'constructor');
    return [d.value, d.writable, d.enumerable, d.configurable];
  }

  switch (CASE) {
    // Call (from IteratorNext) applied the callee with
    // GetIntrinsic('%Reflect.apply%').
    case 'reflect-apply':
      Reflect.apply = thrower('Reflect.apply');
      report(mapToArray);
      break;
    // GetIntrinsic parsed its argument with String.prototype.replace and a
    // regex, which looks up RegExp.prototype[Symbol.replace] ...
    case 'regexp-replace':
      RegExp.prototype[Symbol.replace] = thrower('RegExp.prototype[@@replace]');
      report(mapToArray);
      break;
    // ... which looks up RegExp.prototype.exec.
    case 'regexp-exec':
      RegExp.prototype.exec = thrower('RegExp.prototype.exec');
      report(mapToArray);
      break;
    // callBound tested its argument with String.prototype.indexOf on every
    // call; DefineOwnProperty called callBound.
    case 'string-indexof':
      String.prototype.indexOf = thrower('String.prototype.indexOf');
      report(setConstructor);
      break;

    // The internal-slot side channel keeps slots in a WeakMap.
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
    // The Iterator constructor checks subclassing with isPrototypeOf.
    case 'is-prototype-of':
      Object.prototype.isPrototypeOf = thrower(
        'Object.prototype.isPrototypeOf',
      );
      report(function () {
        class Sub extends Iterator {}
        var s = new Sub();
        return [s instanceof Iterator, s.constructor === Sub];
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

// IS-PROTOTYPE-OF: is-prototype-of: [true,true]
// IS-PROTOTYPE-OF-NEXT: ran: none

// IS-EXTENSIBLE: is-extensible: [5,true,true,true]
// IS-EXTENSIBLE-NEXT: ran: none

// DEFINE-PROPERTY: define-property: [5,true,true,true]
// DEFINE-PROPERTY-NEXT: ran: none

// REGEXP-STATICS: regexp-statics at start: ["","","",""]
// REGEXP-STATICS-NEXT: regexp-statics: sentinel
