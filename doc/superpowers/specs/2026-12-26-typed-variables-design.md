# Typed variables in the IR

IRGen gives every variable and parameter the IR type `any`, also in typed mode, where
its type is known. This design gives each one its declared type, and defines what an
unassigned one holds. Line numbers are at master `7cbde0b72c73`; paths are relative to
`xplat/static_h`.

Decisions of the owner (2026-12-26):
- An unassigned variable behaves like an unassigned field: it has the default value of
  its type, including `0` for `number`.
- Typed mode has no TDZ. Variables of types without a default use `uninit` in all modes
  to track that they have no value.

## Problem

**The IR is wrong from the start.** `emitScopeDeclarations()` creates variables as `any`
(`lib/IRGen/ESTreeIRGen-func.cpp:942`, `:982`), and so does `emitParameters()` (`:1180`).
`genExpression()` then casts each read back to the declared type with a
`CheckedTypeCastInst` (`narrowToFlowType()`, `lib/IRGen/ESTreeIRGen-expr.cpp:19`).
TypeInference has to find the types again that the source states, and cannot always do so.
Of the 2,732 casts in `richards-typed` at `-O0`, 2,270 are on loads of variables.

**Variables and fields disagree.** `let x: number;` stores `undefined`, with a flag to
skip the narrowing that would reject it (`lib/IRGen/ESTreeIRGen-stmt.cpp:255-264`). The
cast of a later read then throws "TypeError: Checked cast failed". No rule says so; it
follows from the variable being `any`. For `symbol`, `typeof x` even returns `"undefined"`.
A field of type `number` starts as `0` (`getDefaultInitValue()`,
`lib/IRGen/ESTreeIRGen-typed-class.cpp:633`).

`uninit` was added to the IR for variables like these (D52296535), but only fields use it.

## Behavior

| `let x: T;` | A read now | A read in the new design |
|---|---|---|
| `number`, `string`, `boolean`, `bigint`, `c_ptr` | TypeError | `0`, `""`, `false`, `0n`, a null pointer |
| a literal type | TypeError | the literal |
| `null` | TypeError | `null` |
| class, array, tuple, object, function, `symbol` | TypeError | ReferenceError |
| `?T`, `any`, `mixed`, `void`, a union with `void` | `undefined` | `undefined` |
| another union | TypeError | the default of one of its types; ReferenceError if none has one |

`typeof x` skips the cast, so today it gives `"undefined"` for all types. In the new design it is
a read like any other.

`T` is the declared type or the one inferred from the initializer. A variable with neither is
`any`, and so are global variables of a script, whose annotations are ignored
(`lib/Sema/FlowChecker.cpp:2514-2537`).

The table also holds for a read that runs before the declaration, by an early `var` read or by
a closure, and for class names. `let x: T;` sets the variable to this first value again, also if
it was assigned before the declaration, as in untyped code.

`-Xenable-tdz` with `-typed` becomes an error. `-test262`, which turns TDZ on in `shermes`, no
longer does so in typed mode.

Untyped code does not change.

## Design

**Type and first value.** One function, `getVariableStorage(decl, tdz)`, returns both for a
declaration:

| Declaration | Type | First value |
|---|---|---|
| has a Flow type with a default | that type | the default |
| has a Flow type without one (`TypeContext::isIDZType()`, `lib/IR/TypeContext.cpp:1370`), or is a native function | that type or `uninit` | `uninit` |
| has no Flow type, TDZ off | `any` | `undefined` |
| has no Flow type, TDZ on | `any` or `empty` | `empty` |

All places that initialize a variable use it: the scope prologue, parameters, a `let`
without an initializer, and loop variables.

**Loop variables.** With block scoping, which typed mode always has, each iteration has its own
variables, so they start with their first value in each one. In a `for` loop they are copies of
the variables of the previous iteration, and only the first copy needs a first value. In
`for-of` and `for-in`, only expressions in a pattern can read a variable before the loop
assigns it, as in `for (const {a = b, b} of rows)`. So IRGen stores the first values at the
start of an iteration if the left side is a pattern. In untyped code without block scoping, all
iterations share the variables. A closure from an earlier iteration can still read them, so
they only get their first value before the loop.

**Variables that are never read first.** A function declaration, the name of a function
expression, and a parameter of a simple parameter list are stored at the start of their scope,
before any code can read them. They get their declared type without `uninit`, so their loads
need no check. Today IRGen stores `undefined` to a hoisted function's variable and then
searches for that store to delete it (`emitHoistedFunctionDeclaration()`). It now does not
store it, and the search goes away.

**Loads.** `emitLoad()` adds `ThrowIfInst` with `uninit` if the type of the variable has
`uninit`. It is the only place that does, so class members no longer need their own check
(`emitLoadClassMemberVar()`, `ESTreeIRGen-expr.cpp:1671`). Loads that only copy a loop variable
do not go through `emitLoad()`, and can copy `uninit`.

`TDZDedup` and TypeInference already remove checks of `uninit`, because fields have them. But a
variable can become `uninit` again, which a field cannot: `let x: T;` resets it, and so does the
start of its scope in a loop. `TDZDedup` handled neither a reset during a call, by a generator,
nor one on only one of the ways to a block, such as from inside a `try`, nor one between a load
and its check. The first is possible today with `-Xenable-tdz`. All are fixed in a commit below
this one.

A home object variable (`?C.prototype`) has no first store and no check. It gets its value right
after the class does, a program cannot assign the name of a class, and code that uses the class
by name checks the class first. `new` through another variable can still load it too early,
because typed `new` uses the home object of the static class and not the one of the constructor
that the variable holds. That is so on master too (dz `01a27833-c96c`), and is not changed here.

**First stores.** A new environment holds `undefined`, so `OptEnvironmentInit` removes stores of
`undefined` to it. It must also do that for `uninit`, which is the same value at runtime
(`lib/BCGen/HBC/ISel.cpp:2069`, `lib/BCGen/SH/SH.cpp:703`). The store of a default like `0` stays,
if the variable is captured and code runs before the first assignment.

**Class members** that live in variables start as `empty` today when they have no default
(`getClassMemberVarInit()`, `ESTreeIRGen-typed-class.cpp:691`). They become `uninit`, like
everything else. HBC can check a value for `empty` or for `uninit` but not for both
(`lib/BCGen/HBC/ISel.cpp:1667`). That is enough, because no typed variable can be both.

**Stores.** A value must fit the type of its variable, which the IR verifier checks. The
`narrow` flag of `LReference::emitStore()` is no longer needed.

**Library functions.** The bodies of the typed library's builtins, such as `charAt`, are not
type checked (`lib/Sema/FlowChecker.cpp:362`), so IRGen compiles them as untyped functions,
although their declarations have a type. Their variables get the type `object`. All of them are
declared at the top level of the library, so they always have a value. A program can also
declare such a builtin in a block, and call it when the block did not run. There, the variable
can be `uninit` and its loads are checked, after the receiver is evaluated. Today such a call
throws a TypeError.

**A `var` with the name of a parameter.** If the parameters contain expressions, which are
default values and computed keys of patterns, a `var` in the body with the name of a parameter
is a separate variable. It starts with the value of the parameter
(`ESTreeIRGen-func.cpp:1033-1057`). A typed variable cannot hold any value, so:
- the FlowChecker reports an error if an initializer with the type of the parameter would be
  one, unless a function declaration with that name provides the value;
- IRGen casts the value if an initializer would be cast, for example from `any`, or from
  `?number` to `number`.

      function f(a: string = 'x') { var a: number = 5; }  // new compile error
      function g(a: any = 'x') { var a: number = 5; }     // g() now throws a TypeError

  Without expressions the two are one variable, and the first form is already an error. A
  function declaration with the name of the parameter then replaces its value, so the
  FlowChecker reports an error if the type of the function does not fit that of the parameter:

      function h(a: number) { function a() {} }           // new compile error

## What is lost

- A closure that reads a `number` before its declaration gets `0` and no error. The same
  holds for `string`, `boolean`, `bigint` and literal types.
- At `-O0`, a typed function that is called through `any` with a wrong argument throws when
  it reads the parameter, because of the casts on loads. That check was never a design, and
  at `-O` it was already gone. It ends at `-O0` too. Checking such calls is unimplemented
  functionality, and needs its own design.
- With TDZ on, some reads before the declaration are compile-time errors. In typed mode,
  only the existing "Cannot construct class before its definition" remains.

## Results

The full test suite passes with ASan, after the IR text in about 70 tests was updated for the
new types.

**Bugs in master** that it brought up are fixed in the three commits below this one:
- `SimpleMem2Reg` creates a phi without entries if a class is used before its declaration, and
  `Mem2Reg` fails an assertion (dz `01a2b580-73db`).
- `TDZDedup` removes a needed check of a variable that is reset (dz `01a2b59a-7f84` and
  `01a2b111-4dca`).
- The variables of each iteration of `for-of` and `for-in` have no TDZ (dz `01a2b59a-82e1`).

**Untyped code.** 2,786 programs from `test/` and `benchmarks/`, compiled in five modes, give
the same IR, with two exceptions: one test loses a dead load, and `pdfjs` has some phis in
another order, with bytecode of the same size.

**Typed code**, instructions executed (callgrind, Release):

| | `-O0` run | `-O` run | Compile at `-O` |
|---|---|---|---|
| `richards-typed` | -39% | **+2.2%** | -10% |
| `nbody` | -55% | -0.2% | -9% |
| `raytracer` | | | -8% |
| `widgets.js` | | | -5% |

Compiling `pdfjs` and `typescript`, which are untyped, does not get slower (0.0% and -0.2%).

**`richards-typed` gets slower at `-O`** although its IR shrinks from 1,786 to 1,475
instructions. The inliner takes functions of up to 50 instructions plus the number of
parameters, and counts casts that later passes remove. Without them `checkPriorityAdd` has 50
instead of 58, at a limit of 53, so it is inlined into `queue`. That grows from 26 to 80, too
large to be inlined into its three callers. On master, `queue` stays at 35 and is inlined.
Master has the same problem at other limits:

| `-Xinline-max-size` | Master | This design |
|---|---|---|
| 45 | 6,166 million | 6,144 million |
| 50 (default) | 6,166 | 6,316 |
| 55, 60 | 6,338 | 6,316 |
| 70 | 6,166 | 6,144 |

At all 13 other limits tried, from 0 to 150, this design is 0.3 to 0.4% faster.
Native code behaves the same way: 117 ms instead of 112 ms at the default limit, and no
difference at 45 and 70. The cause is a weakness of the inliner, dz `01a2b590-276b`: making a
function smaller can make the program slower. With the default settings, this program does pay
for it. The design does not work around it, because any other change to the size of these
functions would have the same effect, and a change to the inliner affects all programs. The
owner has accepted this (2026-12-26).

## Tests

| Test | Fails if |
|---|---|
| `test/hermes/flow/unassigned-variables.js`: each row of the table, early reads, partial assignment, loops, parameters, generators, in both backends at `-O0` and `-O` | a variable starts with another value, or a load is not checked. Fails on master from the first line |
| `test/IRGen/flow/variable-types.js`: types and first stores of variables, parameters, function and class names, and class members; at `-O`, no cast and no check for a captured `number` | a variable is `any` or its loads are cast |
| `test/BCGen/HBC/flow/opt-environment-init-uninit.js` | `uninit` is stored to a new environment, or a default value is not |
| `test/Sema/flow/var-copied-from-param-error.js` | the new compile error is missing, or reported for types that can flow |
| `test/hermes/flow/tdz-error.js` | `-typed -Xenable-tdz` is accepted |
| `test/hermes/flow/builtin-in-block.js` | the variable of a builtin in a block is not checked |

The existing IR tests change in the types of variables, in their first values, in casts that go
away and in checks for `uninit`, and in nothing else.

`doc/TypedLanguage.md` gets a section "Initial Values", and `doc/Features.md` says that typed
mode has no TDZ.

## Alternatives

- **`uninit` for all types, also `number`.** Every early read would be an error. But a
  captured `number` could then not be a plain number, each of its loads would need a check,
  and fields would still differ.
- **Keep the TypeError, as a rule.** The variable of a `number` would have to admit
  `undefined`, with the same cost.
- **Keep TDZ in typed mode.** Variables would need a third state, "declared but not
  assigned", next to "before the declaration", and HBC would need an instruction that checks
  for both.
