/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// RUN: %hermes -lazy %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -Od %s | %FileCheck --match-full-lines %s
// RUN: %hermes -lazy -direct-eval=0 %s | %FileCheck --match-full-lines %s

// `arguments` isn't allowed in the initializer of a class field, also not in an
// arrow function there that is compiled later.

// Every function throws a SyntaxError.
function invalid() {
  'show source';
  return {
    instance() {
      new (class { f = () => { /**/ return arguments; }; })().f();
    },
    static() {
      (class { static f = () => { /**/ return arguments; }; }).f();
    },
    private() {
      new (class {
        #f = () => { /**/ return arguments; };
        g() { this.#f(); }
      })().g();
    },
    staticPrivate() {
      (class {
        static #f = () => { /**/ return arguments; };
        static g() { this.#f(); }
      }).g();
    },
    computedName() {
      new (class { ['f'] = () => { /**/ return arguments; }; })().f();
    },
    typeofArguments() {
      new (class { f = () => { /**/ return typeof arguments; }; })().f();
    },
    parameter() {
      new (class { f = (x = arguments) => { /**/ return x; }; })().f();
    },
    calledInInitializer() {
      new (class { f = (() => { /**/ return arguments; })(); })();
    },
    nestedArrow() {
      new (class {
        f = () => { /**/ return () => { /**/ return arguments; }; };
      })().f()();
    },
    arrowInExpressionBody() {
      new (class { f = () => () => { /**/ return arguments; }; })().f()();
    },

    // In a class in the initializer.
    keyOfInnerClass() {
      new (class {
        f = class { [(() => { /**/ return arguments; })()]() {} };
      })();
    },
    superclassOfInnerClass() {
      new (class {
        f = class extends (() => { /**/ return arguments; })() {};
      })();
    },
    staticBlockOfInnerClass() {
      new (class {
        f = class { static { (() => { /**/ return arguments; })(); } };
      })();
    },

    // In static blocks.
    staticBlock() {
      (class { static { (() => { /**/ return arguments; })(); } });
    },
    staticBlockAfterField() {
      (class {
        static f = 1;
        static { (() => { /**/ return arguments; })(); }
      });
    },
    fieldInStaticBlock() {
      (class {
        static { new (class { f = () => { /**/ return arguments; }; })().f(); }
      });
    },
  };
}

// Every function returns 42 if it is called with 42.
function valid() {
  'show source';
  return {
    // Other functions in the initializer have their own `arguments`.
    functionInField(x) {
      return new (class {
        f = function() { /**/ return arguments[0]; };
      })().f(x);
    },
    parameterOfFunctionInField(x) {
      return new (class {
        f = function(x, y = arguments[0]) { /**/ return y; };
      })().f(x);
    },
    generatorInField(x) {
      return (class {
        static f = function*() { /**/ yield arguments[0]; };
      }).f(x).next().value;
    },
    methodInField(x) {
      return (class {
        static f = {m() { /**/ return arguments[0]; }};
      }).f.m(x);
    },
    getterInField(x) {
      return (class {
        static f = {get p() { /**/ return arguments.length; }};
      }).f.p + x;
    },
    setterInField(x) {
      var res;
      (class {
        static f = {set p(x) { /**/ res = arguments[0]; }};
      }).f.p = x;
      return res;
    },
    constructorInField(x) {
      return new (class {
        static f = class { constructor() { /**/ this.x = arguments[0]; } };
      }).f(x).x;
    },
    arrowInFunctionInField(x) {
      return new (class {
        f = function() {
          /**/
          return (() => { /**/ return arguments[0]; })();
        };
      })().f(x);
    },
    arrowInMethodOfInnerClass(x) {
      return new (class {
        f = class {
          static m() { return (() => { /**/ return arguments[0]; })(); }
        };
      })().f.m(x);
    },
    functionInArrowInField(x) {
      return new (class {
        f = () => { /**/ return function() { /**/ return arguments[0]; }; };
      })().f()(x);
    },
    eagerFunctionInLazyArrow(x) {
      return new (class {
        f = () => { /**/ return function() { return arguments[0]; }; };
      })().f()(x);
    },
    functionInStaticBlock(x) {
      return (class {
        static {
          this.f = function() {
            return (() => { /**/ return arguments[0]; })();
          };
        }
      }).f(x);
    },

    // These are not in the initializer.
    key() {
      return (class {
        f = 1;
        static g = 1;
        static [(() => { /**/ return arguments[0]; })()]() { return 42; }
      })[42]();
    },
    keyOfField() {
      return (class {
        static [(() => { /**/ return arguments[0]; })()] = 42;
      })[42];
    },
    superclass() {
      return new (class extends (() => {
        /**/
        return {42: Array}[arguments[0]];
      })() { f; })(42).length;
    },
    method(x) {
      return new (class {
        f = 1;
        m() { return (() => { /**/ return arguments[0]; })(); }
      })().m(x);
    },
    privateMethod(x) {
      return new (class {
        f = 1;
        #m() { return (() => { /**/ return arguments[0]; })(); }
        m(x) { return this.#m(x); }
      })().m(x);
    },

    // This isn't a use of `arguments`.
    propertyName() {
      return new (class {
        f = () => { /**/ return {arguments: 42}.arguments; };
      })().f();
    },
  };
}

function runInvalid(cases) {
  var count = 0;
  for (var name in cases) {
    try {
      cases[name]();
      print(name, 'did not throw');
    } catch (e) {
      if (e instanceof SyntaxError &&
          e.message.includes("invalid use of 'arguments'"))
        ++count;
      else
        print(name, e);
    }
  }
  print(count, 'of', Object.keys(cases).length);
}

function runValid(cases) {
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

// `eval` compiles 64 KB or more lazily without any option, except functions
// with a body of less than 160 bytes.
function evalLazily(f) {
  var padding = '/*' + ' '.repeat(160) + '*/';
  return (0, eval)(
    '(' + f.toString().replaceAll('/**/', padding) + ')()' +
    ' '.repeat(65536));
}

print('eval');
runInvalid(evalLazily(invalid));
runValid(evalLazily(valid));
// CHECK-LABEL: eval
// CHECK-NEXT: 16 of 16
// CHECK-NEXT: 18 of 18

print('directly');
runInvalid(invalid());
runValid(valid());
// CHECK-LABEL: directly
// CHECK-NEXT: 16 of 16
// CHECK-NEXT: 18 of 18

// There is no function around this class.
class Global { f = () => { return arguments; }; }
runInvalid({global() { new Global().f(); }});
// CHECK-NEXT: 1 of 1
