---
id: 01a2cc0d-e155-7bd6-b5ad-ffbe78ee5b6b
title: "Flow parser: function types and conditional types as return types of
  arrow functions"
type: task
status: open
resolution: null
component: compiler
assignee: null
created: 2026-12-31T12:23:11.446Z
creator: Tzvetan Mikov <tmikov@gmail.com>
---

Since D138054133 (2026-12-11, flow-parser 0.354), Flow reads a function type with one unnamed
parameter as the return type of an arrow function, if the parentheses contain only a name:

```js
x = (a): (string) => Foo => b;     // Flow: return type `(string) => Foo`, body `b`
((a: any): (string) => void);      // Flow: a type cast
x = (a): (string) => b;            // Flow: error, `=>` expected
```

Hermes follows the older rule. It reads `string` as the return type, so in the first program the
body is `Foo => b`, the second one is a syntax error, and the third one is valid. It also rejects
`x = (a): (T, U) => V => b` and `x = (a): (...T) => V => b`. `x = (a): (x: T) => U => b` is the same in
both.

Conditional types need the same rule. This is a syntax error in Hermes, because `D => b` is read as a
function type:

```js
x = (a): A extends B ? C : D => b;
```

Passing `allowAnonFunctionType_` on to the branches of the conditional type fixes that, but breaks
casts that work now: `((a: any): A extends B ? C : (string) => void)`.

The same diff also changed how Flow reads arrow functions in the middle of `? :`: one with a return
type needs a `:` after it, as in TypeScript.

## Log

- 2026-12-31T12:23:11.446Z  Tzvetan Mikov <tmikov@gmail.com>  created
