---
id: 01a2be07-80a1-7ada-aef1-af5cdf0d0c69
title: Side effects leave out exceptions of large allocations
type: task
status: open
resolution: null
component: compiler
assignee: null
created: 2026-12-28T19:01:32.449Z
creator: Tzvetan Mikov <tmikov@gmail.com>
---

These instructions have no `Throw` in their side effects, but can throw a RangeError. Found by reading the code, not
reproduced:

- `AllocArrayInst`, `AllocFastArrayInst` and `GetTemplateObjectInst`, if the storage for the literal is so large that it
  needs an allocation of its own and the heap is nearly full. That takes a literal with hundreds of thousands of elements.
- `CreateArgumentsInst` and `HBCReifyArgumentsInst`, if the call has that many arguments. With the default size of the
  register stack, such a call fails with a stack overflow before. An embedder can configure a larger one.

So a store before them can be removed although a catch handler can see it. Setting `Throw` on the literals would keep more
stores and loads in ordinary code, so measure that first.

Related: constant folding joins two string literals without checking the length of the result (`evalBinaryOperator()` in
`lib/IR/IREval.cpp`, `simplifyStringConcat()` in `InstSimplify.cpp`). If it is above the limit, loading the literal
ends the process instead of throwing.

## Log

- 2026-12-28T19:01:32.449Z  Tzvetan Mikov <tmikov@gmail.com>  created
