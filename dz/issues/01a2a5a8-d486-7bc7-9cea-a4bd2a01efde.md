---
id: 01a2a5a8-d486-7bc7-9cea-a4bd2a01efde
title: IteratorBegin/IteratorNext/IteratorClose array fast path ignores
  %ArrayIteratorPrototype% mutations
type: bug
status: closed
resolution: fixed
component: vm
assignee: null
created: 2026-12-24T01:27:14.823Z
creator: Tzvetan Mikov <tmikov@fb.com>
---

`Interpreter::caseIteratorBegin` (`lib/VM/Interpreter-slowpaths.cpp:331-351`)
implements a fast path for `JSArray` iteration: when `arr[Symbol.iterator]`
equals `%Array.prototype.values%`, it stores a bare numeric index (`0`) in the
iterator register instead of allocating an `%ArrayIterator%` object.

Subsequent instructions then rely on that numeric sentinel (the same fast path
is duplicated in `_sh_ljs_iterator_begin_rjs`, `_sh_ljs_iterator_next_rjs`, and
`_sh_ljs_iterator_close_rjs` in `lib/VM/Operations.cpp` for JIT and `shermes`):
- `Interpreter::caseIteratorNext` (`lib/VM/Interpreter-slowpaths.cpp:373-410`)
  reads indexed storage directly without consulting
  `%ArrayIteratorPrototype%.next`.
- `CASE(IteratorClose)` (`lib/VM/Interpreter.cpp:3373-3395`) checks
  `if (O1REG(IteratorClose).isObject())` and skips closing completely when the
  iterator register holds a numeric index, never consulting
  `%ArrayIteratorPrototype%.return`.

As a result, a `%ArrayIteratorPrototype%.return` installed before the iterator
is closed (before the loop, mid-loop, or across a `yield`/`await` suspension),
and a `%ArrayIteratorPrototype%.next` replaced before `IteratorBegin`, are
silently ignored for array `for-of` loops and `ArrayPattern` destructuring in
both IR (`-O`/`-O0`) and Direct (`-Od`) modes. A `.next` replaced after
`IteratorBegin` must stay ignored, because `GetIterator` reads `next` only
once:

1. `for (const x of [1, 2]) { ArrayIterProto.return = ...; break; }` —
   `IteratorClose` sees a numeric `iterReg`, skips `iteratorClose()`, and never
   invokes the installed `.return()` method.
2. `ArrayIterProto.return = ...; const [a] = [1, 2];` — closing the unfinished
   array-destructuring iterator never invokes `.return()`.
3. `ArrayIterProto.next = ...; for (const x of [1, 2]) { ... }` —
   `IteratorBegin` only checks `arr[Symbol.iterator] === %Array.prototype.values%`,
   not whether `%ArrayIteratorPrototype%.next` was modified, so `IteratorNext`
   reads raw array indices instead of calling the overridden `.next()`.
4. Inside a generator (`function* g() { for (const x of [1, 2]) yield x; }`),
   installing `ArrayIterProto.return` while suspended and calling `it.return()`
   likewise misses `.return()`.

Possible fix: track `%ArrayIteratorPrototype%` validity on `Runtime` (a fast
boolean or property-watch invalidation when `.next` or `.return` is defined or
modified on `%ArrayIteratorPrototype%` or its prototype chain) across both the
interpreter and `lib/VM/Operations.cpp`: check `.next` validity only in
`IteratorBegin` (falling back to the slow path when already modified, while any
iterator materialized later keeps the original `next`), and check `.return`
validity on `IteratorClose` when closing a numeric index.

Expected-to-fail lit tests (both IR and Direct mode):
- `test/hermes/array-iterator-proto-mutation.js` (IR mode: `%hermes`)
- `test/BCGen/HBC/Direct/array-iterator-proto-mutation.js` (Direct mode: `%hermes -Od`)

## Log

- 2026-12-24T01:27:14.823Z  Tzvetan Mikov <tmikov@fb.com>  created
- 2026-12-26T05:03:38.907Z  Tzvetan Mikov <tmikov@meta.com>  status: open -> closed (fixed)
    IteratorBegin iterates by index only if %ArrayIteratorPrototype%.next is the builtin. IteratorClose gets the source array, and calls `return` if array iterators have or inherit it.
