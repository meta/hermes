# `with` statements

Date: 2026-12-29. Line numbers refer to commit 39a983dab648. Status: implemented
by the next commits.

## Summary

`with` can be lowered statically. No dynamic scopes, no new bytecode
instructions and no new IR instructions are needed. The bytecode of code without
`with` does not change, except for the name of a function in the head of a `for-in`
(see item 5 below).

This is possible because Hermes has no local `eval`: nothing can add a variable
to an enclosing scope at runtime. A name inside `with (o)` therefore has exactly
two meanings, "property of `o`" or "the declaration the resolver finds today",
and only the choice between them is made at runtime.

    with (o) { x }    ->    base = withResolve("x", o)
                            base ? withGet(base, "x", strict) : <load of x>

This is implemented in both compilers (IR and DirectBCGen).

## Semantics to implement

From ES2026 9.1.1.2 (object environment records) and 14.11:

- HasBinding: `HasProperty(o, N)`, then `Get(o, @@unscopables)`, and the name is
  blocked if `ToBoolean(unscopables[N])`.
- A reference is resolved once, before the right side of an assignment is
  evaluated. `x = (delete o.x, 2)` stores to `o`. V8 gets this wrong.
- Get and set repeat `HasProperty`. If the property is gone, strict code throws a
  `ReferenceError`. Strict functions nested in a `with` are allowed.
- `f()` has `this === o` if `f` was found in `o`. This includes `f?.()`,
  `` f`x` `` and a replaced `eval()`.
- `var x = 1` in the body assigns to `o.x` if it exists, although `x` is declared
  in the function. The same is true for destructuring and `for (var x of ...)`.
- `let`, `const`, class, catch and function declarations in the body are inside of
  the `with`, so they are not affected by it. The Annex B assignment of a
  promoted function to its `var` bypasses the `with`.
- `with` in strict code is an early error. Typed mode is always strict, so
  `FlowChecker` never sees the statement. `hermes-parser` reports the error too, as
  it does for the other errors of strict code, like `delete x`. With `-lazy` it is
  reported when the function is called, like every error found by Sema (dz
  01a2c10a-fa1c).
- HasProperty of a HostObject is always true in Hermes. So if the search reaches a
  HostObject, it ends there, unless the HostObject returns an object for
  `@@unscopables` that blocks the name.

## Sema

- `WithStatementNode` gets a `LexicalScope`. Its only declaration is a hidden one
  of the new kind `Decl::Kind::WithObject`, which holds the object. It has a name
  the lexer can't produce, and is not in the binding table.
- `LexicalScope::innermostWith` points to the closest enclosing `with` scope and is
  inherited from the parent, also across functions. So it also works for lazy
  compilation, where the AST of the parent is gone.
- When an identifier resolves to a declaration outside of the closest `with`
  (compare `depth`), it gets the flag `behindWith_`. The flag fits in the padding of
  `IdentifierDecoration`, so AST nodes don't grow.
- Errors that are only certain if the reference is direct move to runtime for
  such identifiers: assignment to a `const` (`SemanticResolver.cpp:2862`) and the
  static TDZ violations (`ESTreeIRGen.cpp:1596`, `:1668`,
  `DirectFuncEmitter.cpp:3125`).

In parser mode, Sema resolves such identifiers and reports errors and warnings in
the same way. The old `Unresolver` pass, which erased the declaration of such an
identifier, is gone. It ran after the body was resolved, when errors that need the
declaration were already reported, like the one for the assignment to a `const`.

## Lowering

Four private builtins:

| builtin | |
|---|---|
| `toObject(value)` | throws for `undefined` and `null` |
| `withResolve(name, obj...)` | the first object with a binding, innermost first, or `undefined` |
| `withGet(obj, name, strict)` | GetBindingValue |
| `withPut(obj, name, value, strict)` | SetMutableBinding |

`withResolve` takes the objects of all `with` statements between the reference and
its declaration, so an access needs only one search and one branch. Each of these
statements adds one argument. The result doubles as `this` of a call.

All operations on an identifier follow the same pattern: resolve, then branch
between the builtin and the code generated today. Compound assignments resolve
once. In IRGen this is in `LReference`, `genIdentifierExpression()`, the callee of
calls, and `delete`. In DirectBCGen it is a new `DirectLRef::Kind::WithIdent`,
which also keeps such identifiers out of the fast paths for `Kind::Ident`.

### Alternatives

- New instructions, like `with_get_var` in QuickJS: faster dispatch, but needs work
  in the interpreter, both JITs and SH for a rare feature. The builtins work
  everywhere already.
- Emitting `name in obj` and the check of `@@unscopables` as separate IR
  instructions: no builtins, but much more code for each access, repeated for
  each enclosing `with`.
- Rewriting the AST in Sema: calls, `delete`, `typeof` and compound assignment
  can't be expressed without new node types.

## What is easy to miss

Each of these was wrong at some point, or would be without the code for it. All
have tests.

1. **DirectBCGen is required.** `eval()` and `new Function()` use it by default
   (`DirectEval` in `RuntimeConfig`, `lib/VM/JSLib/eval.cpp:50`), and that is where
   template engines (EJS, lodash, Vue 2) use `with`.
2. **Closures need a new environment for each execution**, also without
   `-Xes6-block-scoping`: `for (...) with ({i: i}) fns.push(function () { return i; })`
   is how ES5 code emulates `let`. IRGen creates an inner `VariableScope` if the
   body captures. DirectBCGen has the same rule already for the names of function
   expressions (`DirectFuncEmitter.cpp:1086`), and `with` joins it. The environment
   in IRGen also holds the `let` variables of the body, so they are per execution
   too. DirectBCGen does that only with `-Xes6-block-scoping`, which is needed to
   rely on it.
3. **The async generator transformation** inserts references to
   `HermesAsyncIteratorsInternal` (`AsyncGenerator.cpp:250`) into the user's code. A
   `with` over a Proxy that claims every name would intercept them. The node is
   marked as not affected.
4. **DirectBCGen matches identifiers in the AST** for `arguments.length`,
   `arguments[i]`, `f.apply(x, arguments)` and `Math.imul`
   (`DirectFuncEmitter-expr.cpp:1443`, `:2939`, `:2567`). These must not match behind a
   `with`.
5. **Evaluating an identifier as an assignment target has side effects now**, which
   matters for the order in destructuring (`ESTreeIRGen.cpp:1267`,
   `canStoreWithoutSideEffects()`) and for the initializer in
   `for (var x = init in obj)`. With the change for the latter, an anonymous
   function in this initializer also gets its name, with or without `with`.
6. **Debugger.** `evalInFrame` compiles with no current `LexicalScope`
   (`SemanticResolver.cpp:148`, `ESTreeIRGen.cpp:249`). This had no effect before,
   but it made `exec x` in a paused frame ignore the `with`.
7. **`finally`.** Its code is generated again at each exit from the `try`
   (`ESTreeIRGen-except.cpp:107`), which can be in a `with` inside of the `try`. The
   names in `finally` must not search the object of that `with`. This works
   because a block always has its own `LexicalScope`, which becomes the current one.

## `Array.prototype[Symbol.unscopables]`

Without it `with (array) { values }` finds `Array.prototype.values`, which is the
reason the symbol exists. Creating the object with its 16 properties takes 15K
instructions, 0.3% of the startup. So it is a lazy object, like the native
functions of the standard library: it has the hidden class `lazyObjectClass_`, and
`JSObject::initializeLazyObject()` defines the properties on the first access. Until
now only a `Callable` could be lazy.

Most code that can see a lazy function handles this object the same way. But no
lazy property of a function is enumerable, so code which reads the enumerable
properties directly from the hidden class could ignore laziness. That was the case
in `HermesBuiltin.copyDataProperties()` (`{...obj}`), `exportAll()` and
`JSON.stringify()`, which skips functions before it gets there.

## Results

392 more tests of test262 and mjsunit run now, and all pass with `-O0`, `-O`, `-lazy`,
`-Od` and `-Od -lazy`. 61 tests that match `with (` or `unscopables` still fail in all
of these modes and stay on the skiplist, for other reasons: mostly local `eval`, V8
internals, and completion values. Four of them are caused by the existing bugs in
the next section. `shermes` gives the same result as `hermes` for all but 4 files,
which need test functions that only `hermes` has.

Cost, Release build, callgrind instructions where not noted:

| | before | after |
|---|---|---|
| disassembly of 2,625 files without `with`, `-O`, `-O0`, `-Od` | | identical |
| `hermesc -O typescript.js` | 2,538.6 M | 2,540.7 M (+0.08%) |
| `hermesc -Od typescript.js` | 501.05 M | 501.28 M (+0.04%) |
| `hermes` with an empty file, without libc | | +3,000 (+0.06%) |
| 20,000 times `{...{a, b, c}}` | 31.62 M | 30.25 M (-4.4%) |
| text of `libhermesvm.so` | 4,803,881 | 4,814,889 (+11 KB) |

Time of one access, x86-64, interpreter: 78 ns if the name is found in the object
(including entering the `with`) and 38 ns if not. Node 22 needs 96 and 93 ns. A
plain `o.x` needs about 5 ns.

## Existing bugs that are visible behind a `with`

These are not specific to `with`, and are not fixed here.

- dz 01a2c10a-f8ea: IRGen compiles class heritage and computed class keys as loose
  code. So an assignment there to a read-only property of the object is ignored,
  while DirectBCGen throws.
- dz 01a2c10a-f980: in destructuring, a computed key is converted after the target
  is evaluated. So the target is not found in the object if the `toString()` of the
  key adds it.
- dz 01a2c3a4-e13e: an assignment in strict code to an undeclared global succeeds
  if the right side creates the global. The same happens if the name is not found
  in the object.
- dz 01a2c0d0-9a3b: a function declared in a block is assigned to its `var` at the
  entry of the block.
- dz 01a2c0d0-9ad1: `(x) = function () {}` names the function.

## Decisions

1. `Symbol.unscopables` and `Array.prototype[Symbol.unscopables]` are added.
2. `arguments = 1` stays a compile-time error in loose mode, also behind a `with`
   whose object has that property.
3. `BYTECODE_VERSION` is not increased, although the new builtins change the numbers
   of the JS builtins. So bytecode from an older compiler with version 100 still
   loads, but can call the wrong builtins, and has to be compiled again.

## Not done

- `withGet` could use one lookup instead of two if no Proxy or HostObject is
  involved.
