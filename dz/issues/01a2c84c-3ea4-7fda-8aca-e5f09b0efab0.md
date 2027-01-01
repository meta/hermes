---
id: 01a2c84c-3ea4-7fda-8aca-e5f09b0efab0
title: "Parser: a comma after the rest element of an object pattern is accepted"
type: bug
status: closed
resolution: fixed
component: compiler
assignee: null
created: 2026-12-30T18:52:49.701Z
creator: Tzvetan Mikov <tmikov@gmail.com>
---

These are syntax errors in JavaScript, but `({a, ...b,} = {})` and `({...b,}) => 1` are accepted. An object literal can have a comma after `...b`, and `parseObjectProperties()` doesn't record it. For arrays, `ArrayExpressionNode` has `trailingComma` for this.

## Log

- 2026-12-30T18:52:49.701Z  Tzvetan Mikov <tmikov@gmail.com>  created
- 2026-12-31T13:59:49.671Z  Tzvetan Mikov <tmikov@gmail.com>  status: open -> closed (fixed)
