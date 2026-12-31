/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -O %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -O -direct-eval=0 %s | %FileCheck --match-full-lines %s

// The `arguments` in an arrow function are those of the function around it.
// That has to save them, also if the arrow function is compiled later.

// Every function returns 42 if it is called with 42.
function cases() {
  'show source';
  return {
    // In the parameters.
    initializer() {
      return ((x = arguments[0]) => { /**/ return x; })();
    },
    identity() {
      var x = ((x = arguments) => { /**/ return x; })();
      return x === arguments ? 42 : 'another object';
    },
    objectPattern() {
      return (({x = arguments[0]}) => { /**/ return x; })({});
    },
    arrayPattern() {
      return (([x = arguments[0]]) => { /**/ return x; })([]);
    },
    restPattern() {
      return ((...[x = arguments[0]]) => { /**/ return x; })();
    },
    computedKeyInPattern() {
      return (({[arguments[0]]: x}) => { /**/ return x; })({42: 42});
    },
    propertyInParam() {
      return ((x = {y: arguments[0]}) => { /**/ return x.y; })();
    },
    shorthandInParam() {
      return ((x = {arguments}) => { /**/ return x.arguments[0]; })();
    },
    classKeyInParam() {
      return ((x = class { static [arguments[0]]() { return 42; } }) => {
        /**/
        return x[42]();
      })();
    },
    superclassInParam() {
      return ((x = class extends {42: Array}[arguments[0]] {}) => {
        /**/
        return new x(42).length;
      })();
    },
    arrowInParam() {
      return ((x = (y = arguments[0]) => { /**/ return y; }) => {
        /**/
        return x();
      })();
    },
    asyncArrow() {
      var res;
      (async (x = arguments[0]) => { /**/ res = x; })();
      return res;
    },
    // The other function has its own.
    beforeFunction() {
      return ((x = arguments[0], y = function() { return arguments; }) => {
        /**/
        return x;
      })();
    },
    beforeFunctionParam() {
      return ((x = arguments[0], y = function(z = arguments) {}) => {
        /**/
        return x;
      })();
    },

    // In the body.
    property() {
      return (() => { /**/ return {x: arguments[0]}; })().x;
    },
    shorthand() {
      return (() => { /**/ return {arguments}; })().arguments[0];
    },
    computedKey() {
      return (() => { /**/ return {[arguments[0]]: 42}; })()[42];
    },
    classKey() {
      return (() => {
        /**/
        return class { static [arguments[0]]() { return 42; } };
      })()[42]();
    },
    superclass() {
      return (() => {
        /**/
        return new (class extends {42: Array}[arguments[0]] {})(42).length;
      })();
    },
    arrowInProperty() {
      return (() => { /**/ return {f: () => arguments[0]}; })().f();
    },

    // In the parameters of a function, which has its own.
    inParamOfFunction() {
      return (function(x, f = (y = arguments[0]) => { /**/ return y; }) {
        return f();
      })(42);
    },

    // In other kinds of functions.
    ofGenerator(x) {
      return (function*() {
        yield ((x = arguments[0]) => { /**/ return x; })();
      })(x).next().value;
    },
    ofAsyncFunction(x) {
      var res;
      (async function() {
        ((x = arguments[0]) => { /**/ res = x; })();
      })(x);
      return res;
    },
    ofConstructor(x) {
      return new (class {
        constructor() {
          this.x = ((x = arguments[0]) => { /**/ return x; })();
        }
      })(x).x;
    },
    ofFunctionInClassField(x) {
      return (class {
        static f = function() {
          return ((x = arguments[0]) => { /**/ return x; })();
        };
      }).f(x);
    },
    ofFunctionInStaticBlock(x) {
      return (class {
        static {
          this.f = function() {
            return ((x = arguments[0]) => { /**/ return x; })();
          };
        }
      }).f(x);
    },
  };
}

function run(cases) {
  var count = 0;
  for (var name in cases) {
    var res;
    try {
      res = cases[name](42);
    } catch (e) {
      res = e;
    }
    if (res === 42)
      ++count;
    else
      print(name, res);
  }
  print(count, 'of', Object.keys(cases).length);
}

print('directly');
run(cases());
// CHECK-LABEL: directly
// CHECK-NEXT: 26 of 26

// `eval` compiles 64 KB or more lazily without any option, except functions
// with a body of less than 160 bytes. If the debugger is enabled, this part can
// only fail with -direct-eval=0, because DirectBCGen saves the `arguments` of
// every function that contains an arrow function then.
print('eval');
var padding = ' '.repeat(160);
run((0, eval)(
    '(' + cases.toString().replaceAll('/**/', '/*' + padding + '*/') + ')()' +
    ' '.repeat(65536)));
// CHECK-LABEL: eval
// CHECK-NEXT: 26 of 26
