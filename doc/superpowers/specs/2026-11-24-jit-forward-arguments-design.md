# JIT: forward the caller's arguments without the builtin's call path

dz 01a20bbb-3dec ("React benchmarks: remaining costs", the RayTrace
`apply` item).

## Problem

`f.apply(thisVal, arguments)` forwards a function's own arguments to
another function. The compiler already keeps the `arguments` object from
being created: `LowerBuiltinCalls` rewrites the call, behind a guard that
`.apply` is the real `Function.prototype.apply`, into

```
CallBuiltin r, "HermesBuiltin.applyArguments", 3   ; fn, thisVal
```

(`lib/Optimizer/Scalar/LowerBuiltinCalls.cpp:301-340`). IRGen emits the
same builtin with a third argument, `new.target`, for the implicit
constructor of a derived class, `super(...arguments)`
(`lib/IRGen/ESTreeIRGen-legacy-class.cpp:924-927`).

What is left is the builtin's own path. From JIT code the call goes
through:

1. `_jit_call_builtin` (`lib/VM/JIT/JitHandlers.cpp:1244-1277`): looks
   up the builtin, pushes a native frame for it, opens a
   `GCScopeMarkerRAII`, calls `NativeFunction::_nativeCall`, converts an
   exception into `_sh_throw_current`.
2. `hermesBuiltinApplyArguments`
   (`lib/VM/JSLib/HermesBuiltin.cpp:776-823`): wraps its arguments in
   handles, walks `runtime.getStackFrames()` to find its caller, builds a
   `ScopedNativeCallFrame`, copies the caller's arguments, calls
   `Callable::call` or `Callable::construct`.
3. `JSFunction::_callImpl` (`lib/VM/Callable.cpp:1432-1447`): a
   `GCScope`, then `_callWrapper` (`lib/VM/Callable.cpp:43-84`), which
   opens a `_sh_try` block (a `setjmp`), calls the JIT entry and converts
   the result.

Measured on x86-64 Release, HV64, JIT, from bytecode (2026-11-23/24):

- RayTrace, whose every constructor is Prototype.js's
  `function() { this.initialize.apply(this, arguments); }`
  (`benchmarks/octane/raytrace.js:423-429`): 17-19% of samples are in
  these native functions, the callee's own body excluded.
- A loop of `new V(i, 2, 3)` where `V` forwards to a three-field
  `initialize`: 206-212 cycles per iteration, against 121.5 when the
  wrapper is `function(a, b, c) { this.initialize(a, b, c); }`. No single
  instruction is hot: `hermesBuiltinApplyArguments` has none above 4% of
  its own samples.
- RayTrace with the wrapper rewritten as a plain six-argument call:
  14401 -> 18389 (x1.277), HV32 11804 -> 14106 (x1.195). This is the
  ceiling; it also drops the `.apply` lookup and the guard.

A throwaway spike (branch `spike/apply-forward`, 771bb7cf7, on the
pre-review series) replaced the path with one C++ helper for the call
case only, without a frame for the builtin: RayTrace x1.210 (HV64) and
x1.151 (HV32), 141 cycles per iteration on the loop above, Box2D
unchanged within its 3-4% spread. The full `check-hermes` passed on the
ASan HV64 tree.

## Goal and success criteria

JIT code that executes `CallBuiltin applyArguments` builds the target's
frame and enters the target the way JIT code enters any callee, through
one helper, on both backends. Results, exceptions and stack traces are
what they are today, with the three exceptions listed under "What may
differ".

- RayTrace under the JIT gains at least x1.15 (HV64) and x1.10 (HV32)
  over the parent commit on x86-64. The spike's x1.210 / x1.151 was
  without the builtin's frame, which this design keeps (see "The
  builtin's frame stays").
- No other Octane or React benchmark moves outside its run-to-run
  spread.
- `check-hermes` passes on the x86-64 ASan trees in HV64, HV32 and
  BOXED, and the JIT suite passes on arm64 under qemu in the three heap
  modes.

## Non-goals

- **The interpreter.** Its `CallBuiltin` handler keeps calling the
  builtin (`lib/VM/Interpreter-slowpaths.cpp:991-1019`). Making the
  forward an in-loop call there is worth about x1.13 on RayTrace (8.0K
  -> 9.0K with the plain-call rewrite), but `Ret` leaves the stack
  pointer at the callee's frame
  (`include/hermes/VM/Runtime.h:2483-2491`), which for a frame built
  above the caller's registers is not the caller's frame end, and the
  return path has no place that would pop it. That needs its own design.
  Follow-up issue.
- **Functions that forward twice.** `LowerBuiltinCalls` requires the
  `arguments` object to have one user
  (`LowerBuiltinCalls.cpp:303-304`), so Box2D's
  `K.b2X.apply(this, arguments); this.constructor === K &&
  this.b2X.apply(this, arguments)` (53 of its 135 forwarding functions)
  gets no fast path at all. A compiler change. Follow-up issue.
- **Running the target on the wrapper's own incoming arguments**
  instead of a copy, by replacing the wrapper's frame once the forward
  is the last thing it has to do. `BoundFunction::_boundCall` does
  something related but different: it repacks the outgoing frame it was
  called with, before any frame of its own exists
  (`lib/VM/Callable.cpp:780-812, 868-881`); it does not replace the
  frame of a function that is executing. Replacing one would save the
  argument copy and the metadata stores, applies only where the forward
  is the last thing a function does, and removes the wrapper from stack
  traces. Follow-up issue, to be weighed after this lands.
- A new bytecode instruction. `CallBuiltin` with the `applyArguments`
  index already identifies the operation.
- `HermesBuiltin.apply` and `applyWithNewTarget` (spread calls), and
  `Function.prototype.apply` called with anything but `arguments`.

## Background

### What the JIT emits for CallBuiltin

`Emitter::callBuiltin` (x86-64 `JitEmitter-call.cpp:457-496`, arm64
`:423-462`) syncs every frame register to memory, frees all temporaries
and calls

```cpp
SHLegacyValue _jit_call_builtin(
    SHRuntime *shr, SHLegacyValue *frame, uint32_t argCount,
    uint32_t builtinMethodID);
```

with `frame` the calling function's frame pointer and `argCount` the
bytecode count minus one (the bytecode count includes `this`). The call
is made with `EMIT_RUNTIME_CALL`, which saves the bytecode IP in the
runtime first (x86-64 `JitEmitter-internal.h:46-52`).

The builtin's arguments were stored by the bytecode into the caller's
outgoing registers, which end at `runtime.stackPointer`. The builtin's
frame pointer is therefore `runtime.getStackPointer()`, and its
arguments are `StackFramePtr{sp}.argsBegin()[0..argCount)`
(`include/hermes/VM/StackFrame.h:200-202`): `[0]` the target, `[1]`
`thisVal`, `[2]` `new.target` when `argCount == 3`. The frame's metadata
slots are not written by the bytecode; `_jit_call_builtin` writes them
with `StackFramePtr::initFrame` and sets `thisArg` to `undefined`
(`JitHandlers.cpp:1255-1269`). `getArgRef()` asserts against the frame's
argument count (`StackFrame.h:207-210`), so it cannot be used on a frame
whose metadata is not initialized; the spike hit this assertion.

### How JIT code enters a callee

`Emitter::callImpl` (x86-64 `JitEmitter-call.cpp:239-388`, arm64
`:215-352`) writes the callee, previous frame, saved IP, a null saved
code block and null `SHLocals` into the outgoing metadata slots, then
calls with the runtime as the only argument that matters to a compiled
callee: directly to `codeBlock->jitPtr` when the callee is a
`JSFunction` that has been compiled, otherwise to
`VTable::jitCallArray[kind](runtime, callee)`. That table has an entry
for every `JSObject` kind (`lib/VM/BuildMetadata.cpp:64-69`):

- `JSFunction::_jitCallImpl` (`Callable.cpp:1449-1460`) calls the JIT
  entry if there is one, else `_interpret`, and rethrows a returned
  exception with `_sh_throw_current`.
- `NativeFunction::_jitCallImpl` (`Callable.cpp:1195-1223`),
  `BoundFunction::_jitCallImpl` (`:927-935`) and
  `NativeJSFunction::_jitCallImpl` (`:1046-1049`) do the same for their
  kinds.
- `JSObject::_jitCallImpl` (`JSObject.cpp:2910-2921`) throws "is not a
  function".

A compiled callee takes its frame pointer from `runtime.stackPointer`
on entry (x86-64 `JitEmitter.cpp:323`, arm64 `:356`), checks the native
stack by address first (x86-64 `:287-320`; the JIT refuses to build
without `HERMES_CHECK_NATIVE_STACK`), checks `prohibitInvoke` against
its `new.target` slot (x86-64 `:325-`), and on return sets
`runtime.stackPointer` to its own frame pointer and
`runtime.currentFrame` to the frame's `PreviousFrame` (x86-64
`:528-534`, arm64 `:547-`).

An exception leaves a compiled callee by `longjmp`. The handler that
catches it restores the register stack and current frame from its own
frame, so nothing between the thrower and the handler runs.

### What the builtin does

`hermesBuiltinApplyArguments` (`HermesBuiltin.cpp:776-823`):

1. Target not a `Callable`: `TypeError`, "... is not a function".
2. `new.target` is its third argument, `undefined` when absent
   (`NativeArgs::getArgHandle`).
3. The caller's frame is the second frame from the top; its argument
   count is `n`.
4. `ScopedNativeCallFrame` (`Runtime.h:1995-2030`): needs
   `StackFrameLayout::callerOutgoingRegisters(n)` registers
   (`include/hermes/VMLayouts/StackFrameLayout.h:54`); fails when
   `checkAvailableStack` does or the native stack is overflowing, and
   the builtin then raises a stack overflow. Otherwise it writes the
   metadata with the current frame (the builtin's) as previous frame,
   `runtime.getCurrentIP()` as saved IP, null saved code block and
   `SHLocals`, `n`, the target and `new.target`, and sets `thisArg`.
5. Copies the `n` arguments.
6. `new.target` defined: `Callable::construct`
   (`include/hermes/VM/Callable.h:293-301`), which returns the call's
   result if it is an object and `thisVal` otherwise. Undefined:
   `Callable::call`.

### Stack traces

`JSError` prints a native frame as `at <name> (native)`
(`lib/VM/JSError.cpp:711`). A forward therefore shows as

```
    at inner (file.js:1:39)
    at apply (native)
    at wrap (file.js:2:37)
```

in the interpreter and in JIT code today. The spike, which pushed no
frame for the builtin, lost the middle line under the JIT only.

## Design

### The helper

```cpp
/// HermesBuiltin.applyArguments called from JIT code, with the signature
/// and frame contract of _jit_call_builtin().
SHLegacyValue _jit_forward_arguments(
    SHRuntime *shr, SHLegacyValue *frame, uint32_t argCount,
    uint32_t builtinMethodID);
```

in `lib/VM/JIT/JitHandlers.{h,cpp}`, shared by both backends. With
`sp = runtime.getStackPointer()`, `args = StackFramePtr{sp}.argsBegin()`
and `caller = StackFramePtr{toPHV(frame)}`:

1. `fn = args[0]`; `newTarget = argCount > 2 ? args[2] : undefined`;
   `n = caller.getArgCount()`;
   `regs = StackFrameLayout::callerOutgoingRegisters(n)`.
2. **Decline.** If `fn` is not a `Callable`, or
   `!runtime.checkAvailableStack(regs)`, return
   `_jit_call_builtin(shr, frame, argCount, builtinMethodID)`. Nothing
   has been written yet, so the builtin sees exactly the state it would
   have seen, and raises the `TypeError` or the stack overflow itself.
3. **The builtin's frame.** `initFrame(sp, caller, runtime.getCurrentIP(),
   nullptr, nullptr, argCount, <the builtin's NativeFunction>, undefined)`
   and `thisArg = undefined`: what `_jit_call_builtin` writes
   (`JitHandlers.cpp:1255-1269`). Then make it the current frame with
   `runtime.setCurrentFrameToTopOfStack()` (`Runtime.h:2478-2481`), as
   `NativeFunction::runNativeCallBody` does
   (`include/hermes/VM/Callable.h:855`). A compiled callee never reads
   the current frame, but `BoundFunction::_boundCall` takes
   `runtime.getCurrentFrame()` as the previous frame of the frame it
   builds for its target (`Callable.cpp:873-881`) and asserts that the
   current frame is unchanged when the target returns (`:891-893`).
   On the fast path, count the call in `JitCounter::NumForwardedCalls`
   (see "Counter").
4. **The target's frame.** `stack = runtime.allocUninitializedStack(regs)`;
   `initFrame(stack, StackFramePtr{sp}, runtime.getCurrentIP(), nullptr,
   nullptr, n, fn, newTarget)`; `thisArg = args[1]`; copy the `n`
   arguments from `caller`. This is what `ScopedNativeCallFrame` and the
   copy loop produce.
5. **Call.** `res = VTable::jitCallArray[kind(fn)](&runtime, callee)`.
6. **Return.** Every callee kind leaves `runtime.currentFrame` at the
   builtin's frame and `runtime.stackPointer` at the target frame's
   pointer: a compiled or interpreted function restores both from its
   own frame (x86-64 `JitEmitter.cpp:528-534`; `Runtime.h:2483-2491`
   for the interpreter's `Ret`), `NativeFunction::_jitCallImpl` does
   the same with `restoreStackAndPreviousFrame` (`Callable.cpp:1221`),
   and `_boundCall` pops to the frame it was given and restores its
   metadata (`:896-914`). `runtime.restoreStackAndPreviousFrame(
   StackFramePtr{sp})` then sets the stack pointer back to `sp` and the
   current frame to `caller`; its assertion that the current frame is
   the one passed holds by the previous sentence.
7. **Construct.** If `newTarget` was defined and `res` is not an object,
   the result is `args[1]`, read from the frame again after the call.

The helper has no handles, no `GCScope`, no `Locals` and no destructors.

### The emitter

In `Emitter::callBuiltin`, both backends: when `builtinIndex ==
BuiltinMethod::HermesBuiltin_applyArguments`, call
`_jit_forward_arguments` instead of `_jit_call_builtin`. Registers,
arguments and the result are unchanged, so nothing else in the function
moves. `CallBuiltinLong` reaches the same function.

### The builtin's frame stays

The helper pushes the builtin's frame (step 3) although nothing runs in
it. Two things read it:

- **The wrapper's own catch dispatch.** When an exception reaches a
  compiled function from a callee, `_jit_find_catch_target` takes the
  throwing bytecode IP from the `SavedIP` slot of the frame that starts
  right above the function's registers
  (`lib/VM/JIT/JitHandlers.cpp:1196-1211`), and looks that IP up in the
  exception table. For a wrapper with a `try` around its forward, that
  frame is the builtin's, at `sp`. Its `SavedIP` must therefore be the
  `CallBuiltin`'s IP, which step 3 writes. The spike did not write it,
  so its dispatch read whatever an earlier call from the same function
  had left there; `try { return f.apply(this, arguments); } finally
  { ... }` (React's scheduler has this shape) would have picked a handler
  by a stale IP.
- **Stack traces.** Without the frame `e.stack` loses the
  `at apply (native)` line under the JIT only.

The cost is eight stores per call. The frame is also the current frame
during the dispatch and the target's `PreviousFrame`, so every stack
walker reads all of its slots (`getCalleeCodeBlock()` takes a callee
slot that is not an object for a `CodeBlock *`,
`include/hermes/VM/StackFrame-inline.h:27-37`). It cannot be written in
part. Removing it, should the interpreter's follow-up drop the trace
line, needs its own frame-chain and catch-dispatch design.

### Counter

`JitCounter::NumForwardedCalls` (`include/hermes/VM/JIT/JitCounters.h`),
incremented by the helper with `runtime.getJITContext().incrementCounter`
after the decline check, as the GetById helpers count
`NumByIdChainRefreshes` (`JitHandlers.cpp:963`). It is printed at exit
under `-Xjit-emit-counters` (`lib/ConsoleHost/ConsoleHost.cpp:1131-1133`).
It is what lets a test tell the helper's fast path from a decline, which
by design produce the same output.

### Safepoints, and what is held across them

The only call that can allocate, run JS or throw is step 5.

- Before it the helper holds raw values (`fn`, `newTarget`, the callee
  pointer) across no allocation: `checkAvailableStack`,
  `allocUninitializedStack`, `initFrame` and `incrementCounter` do not
  allocate. Every slot between the old and the new stack pointer is
  written before step 5, so the collector never scans an uninitialized
  slot. `initFrame` writes seven of the eight non-argument slots and the
  helper writes `thisArg`, for both frames.
- After it the helper uses only `res`, `sp` (a pointer into the register
  stack, which does not move) and `args[1]`, which it reads from the
  frame: the slot is below `sp`, so it was a root for the whole call.
  A copy of `args[1]` taken before the call would be stale after a
  moving collection.

### Exceptions

An exception leaves step 5 by `longjmp` (`_sh_throw_current`), from a
compiled callee directly and from the other kinds through their table
entry, each of which closes its own scopes before it throws:
`JSFunction::_jitCallImpl` holds none (`Callable.cpp:1449-1460`),
`NativeFunction::_jitCallImpl` runs the native function and its
`GCScopeMarkerRAII` and depth tracker inside a lambda and throws after
it returns (`:1198-1219`), and `BoundFunction::_jitCallImpl` does the
same around `_boundCall` (`:928-933`). The helper itself registers
nothing, so the jump skips nothing of the helper's.

Whoever catches restores the register stack from its own frame:
compiled code through `_sh_catch_no_pop`, which sets `shLocals`, pops
the stack pointer to the end of the catching function's registers and
makes its frame current (`lib/VM/StaticH.cpp:344-354`); a native caller
through `_callWrapper`'s `_sh_catch` (`Callable.cpp:76-80`). Both the
builtin's frame and the target's are above that point and are simply
dropped. Neither restores a `GCScope`; that is so for every exception
that crosses compiled frames today, and the helper adds no handles.

The catcher may be the forwarding wrapper itself; see "The builtin's
frame stays" for what its dispatch reads.

### What may differ

1. **Native stack exhaustion.** The builtin path checks the native
   stack in `runNativeCallBody` before the builtin's frame is current
   (`Callable.h:848-855`) and again in `ScopedNativeCallFrame`
   (`Runtime.h:1977-1982`). The helper does not check. The callee does:
   in its prologue if compiled (x86-64 `JitEmitter.cpp:287-320`), in
   `interpretFunction` if interpreted (`lib/VM/Interpreter.cpp:565`),
   in `NativeFunction::_jitCallImpl` (`Callable.cpp:1199`) and in
   `_boundCall` (`:774`). `NativeJSFunction::_jitCallImpl`
   (`:1046-1049`) checks nothing itself. That is the coverage of any
   call from compiled code, and it is enough to bound recursion: a
   forward is always made by a compiled function, whose own prologue
   check runs on every activation, so no cycle through the helper is
   unchecked. What differs from the builtin is where the overflow is
   noticed: the recursion depth reached, and so the side effects run
   before the `RangeError`, and which frame is current when the error
   captures its trace. Native-stack depth already differs between the
   interpreter and the JIT and between builds; no test pins it.
2. **`HERMESVM_PROFILER_NATIVECALL` builds.** `runNativeCallBody` counts
   and times native calls (`Callable.h:863-`); the `_jitCallImpl`
   entries do not. Under that option the builtin's own call and a
   forwarded call of a native target stop being counted, as every native
   call made from compiled code already is.
3. **Handle sanitizer.** `Callable::call` calls
   `runtime.potentiallyMoveHeap()` (`Callable.h:279-285`); calls from
   compiled code do not, and neither does the helper. One stress point
   fewer, no behaviour.

### Input classes, traced

| Input | Builtin today | Helper |
|---|---|---|
| target not callable | `TypeError` | declines to the builtin |
| register stack too small for the target's outgoing frame | stack overflow from the builtin | declines to the builtin |
| call, compiled `JSFunction` | `_callWrapper` -> JIT entry | `JSFunction::_jitCallImpl` -> JIT entry |
| call, interpreted or lazy `JSFunction` | `_interpret` | `JSFunction::_jitCallImpl` -> `_interpret` |
| native or bound target | `Callable::call` -> vtable | its `_jitCallImpl` |
| class constructor called without `new` | callee's `prohibitInvoke` check | same check, same callee |
| construct, result an object | the result | the result |
| construct, result not an object | `thisVal` | `args[1]` |
| callee throws, caught outside the wrapper | `ExecutionStatus` chain, then `_sh_throw_current` | `longjmp` through the helper |
| callee throws, caught by the wrapper | dispatch by `runtime.currentIP`: the builtin's frame is popped before the rethrow | dispatch by the builtin frame's `SavedIP`, written in step 3 |
| native stack exhausted | builtin raises, or callee does | callee raises (see "What may differ") |
| `n == 0`, `n` large | copy loop | copy loop |

### Docs

`doc/JIT.md`, "Calls to JS (`callImpl`)": a paragraph on the forward:
what the helper builds, the two readers of the builtin's frame, and
that the interpreter still calls the builtin. The counter goes in the
list of counters there, if the document has one.

## Testing

Every case runs in the interpreter (the reference), with `-Xjit=force`
and with `-Xjit -Xjit-threshold=4`; the JIT runs must print what the
interpreter prints, and `FileCheck` pins the output. Each case names the
mutation it must fail on; the build applies every mutation on x86-64 and
arm64, in the three heap modes, and checks the failure.

A decline and the fast path print the same thing by design, so output
alone cannot show which ran. Two things do:

- The emission test (5) shows a `CallBuiltin applyArguments` site
  calling `_jit_forward_arguments`.
- Under `-Xjit=force` every wrapper is compiled before its first call,
  so `NumForwardedCalls` at exit is an exact number, derived in the test
  file from its loop counts: the number of forwards the file makes that
  must take the fast path. It is that number only if every one of those
  sites called the helper and none declined. *Fails on: the helper
  always declining.*

### 1. `test/jit/forward-arguments.js`: calls

- `this` and 0, 1, 7 and 300 arguments of every kind, read back through
  the target's `arguments` (length and values). *Fails on: copying
  `n - 1` arguments; taking `thisArg` from `args[0]`.*
- A forward followed by ordinary calls in the same function, in a loop.
  *Fails on: step 6 omitted (the next call's frame lands on the wrong
  slots).*
- Targets, each also made to throw so that `e.stack` shows the frames:
  a compiled function; a function called once through a wrapper that is
  already hot (threshold run: interpreted on that call); a native
  (`Math.max`, and `JSON.parse` for the throw); a bound function with bound arguments; a bound function bound
  again; a callable `Proxy` with an `apply` trap. *Fails on: the
  builtin's frame not made current in step 3 (a bound target's trace
  loses the `apply` line, and a debug build asserts); the target frame's
  `PreviousFrame` set to the caller (the same line is lost for every
  target).*
- A generator function and an async function as targets. The forward
  only creates the generator; its body runs in a later `next()`, after
  the forward has returned, so the values it yields are what is checked
  (they come from the forwarded arguments). For a trace that contains
  the forward, the generator has a parameter initializer that throws,
  which runs during the call. The async function throws before its
  first `await`; the rejection is observed and its error's trace, which
  was captured during the call, is printed. No trace created after a
  resumption is expected to contain the forward.
- `at apply (native)` between the target and the wrapper in a trace
  caught by the wrapper's caller. *Fails on: the builtin frame's callee
  slot not written.*
- A target that calls `gc()`, forwarded young objects that the wrapper's
  caller reads afterwards. `gc()` evacuates the young generation, so
  the objects move.

### 2. `test/jit/forward-arguments-catch.js`: the wrapper catches

The wrapper has the `try`, in these shapes: `try/catch` around the
forward; `try/finally` (the React shape) with the exception caught one
compiled frame further out; two nested `try` regions with different
handlers, the forward in the inner one and, in another function, between
the two; a `catch` that rethrows. After each catch the wrapper allocates
and forwards again, through a second forwarding function that makes an
ordinary call after its forward. Throwers: a compiled target (jumps
directly), an interpreted one (returns the exception to `_jitCallImpl`),
a native one, a bound one, and one that throws a value made before the
call. The last is what lets a wrong `SavedIP` show as the wrong handler:
in a debug build an `Error` created during the forward walks the frames
and asserts on that slot first (`lib/VM/JSError.cpp:490`). *Fails on: `SavedIP` of the builtin's frame not written, or
written as null (no handler or the wrong handler runs); step 6 omitted
on the forward after the catch.*

### 3. `test/jit/forward-arguments-construct.js`: construct

The implicit constructor of a derived class, `new B(1, 2)`, with the
base reading `new.target` and `arguments.length`. Bases: a class; a
function that returns an object; a function that returns a primitive
after calling `gc()`, with the receiver's identity and properties
checked afterwards; a bound function; a `Proxy` with a `construct`
trap. A class constructor forwarded to without `new` throws the same
`TypeError`. The file also runs under `-lazy`, where each base is a lazy
function when it is first forwarded to. This is the only place a lazy
target can be tested: the optimizer does not run `LowerBuiltinCalls`
under `-lazy` (a `-Xdump-jitcode` run of a `-lazy` file shows no
`applyArguments` site for `f.apply(this, arguments)`), while the implicit
constructor's forward comes from IRGen and is there either way. *Fails on: `newTarget` not forwarded; step 7 omitted; step
7 testing the wrong value; step 7 returning a copy of `args[1]` taken
before the call (stale after the collection).*

### 4. `test/jit/forward-arguments-decline.js`: declines

- A target that is not callable, in the shape the compiler lowers:
  `var o = {apply: Function.prototype.apply}` and `o.apply(this,
  arguments)`, so that the guard passes and the builtin's first argument
  is `o`; and a primitive receiver, `(5).apply(this, arguments)` after
  `Number.prototype.apply = Function.prototype.apply`, so that it is not
  an object at all. The same `TypeError` message as the interpreter.
  *Fails on: the callable check removed. For the object the output does
  not change (`JSObject::_jitCallImpl`, `JSObject.cpp:2910-2921`, raises
  the same error with the builtin's frame already current); what changes
  is `NumForwardedCalls`, which then counts the declined calls too. The
  primitive is cast to a cell and crashes.*
- The register-stack boundary, under a pinned `-max-register-stack=N`
  (`include/hermes/VM/RuntimeFlags.h:120`). The driver calls
  `wrap.apply(null, a)` with arrays of increasing length `n` over a
  range that crosses the point where the forward's outgoing frame stops
  fitting, catches each `RangeError`, and prints the largest `n` that
  succeeded. The target is a native function (`Math.max`), which takes
  no registers of its own. A JS target would not do: the interpreter
  allocates a function's registers with the 32-register reserve
  (`checkAndAllocStack`, `lib/VM/Interpreter.cpp:617, 1321`) and a
  compiled prologue allocates them without it (x86-64
  `JitEmitter.cpp:380-398`), so the two tiers would already disagree
  about the last `n` that fits, whatever the helper does.

  The register stack has the same contents in both tiers at the forward
  (the frames are the bytecode's, whoever executes it), so the
  interpreter's largest `n` is the reference and the JIT runs must print
  the same number. Each step of `n` shrinks the room left over after the
  outgoing frame by two registers (the wrapper's incoming frame grows by
  one and the outgoing frame by one). `checkAvailableStack(regs)` wants
  `regs + 32` registers free (`include/hermes/VM/sh_runtime.h:250-270`),
  and the builtin applies the same test, so the correct helper stops
  where the leftover drops below 32. *Fails on: the capacity check
  removed. `allocUninitializedStack` needs only `regs`
  (`sh_runtime.h:277-282`) and the native target needs nothing more, so
  the mutated helper also succeeds for the sixteen values of `n` whose
  leftover is between 0 and 31, and prints a larger number. Beyond that
  the allocation's assertion fires in a debug build.* The plan confirms
  on the unmutated build that the two tiers print the same `n`.
- Recursion through a forward until a `RangeError`, then ordinary
  forwards, which must still work. A smoke test; no mutation is claimed
  for it.

### 5. Emission

Pinned per backend the way the existing `*-emitted.js` tests are
(`-Xdump-jitcode`): the `CallBuiltin applyArguments` site calls
`_jit_forward_arguments`, and another builtin's site in the same file
still calls `_jit_call_builtin`. *Fails before the change, and on a
wrong index comparison in the emitter.*

### Not tested

- `NativeJSFunction` targets: they exist only in a runtime linked with
  natively compiled units, which no lit configuration of the JIT has.
  The helper reaches them through the same table index as every other
  kind.
- The exact depth and trace of native-stack exhaustion ("What may
  differ").

Tests 1 to 4 pass before the change too: the behaviour is the same by
design. The counter, the dump and the mutations are what tie them to the
new code.

## Benchmarks

x86-64 Release, JIT, from each build's own bytecode, `taskset -c 2`,
rotated order, medians of 9: RayTrace, Box2D, the rest of Octane and the
React set, HV64 and HV32, against the parent commit. arm64 has no
hardware here and is tested for correctness only.

## Follow-ups to file as dz issues

- Interpreter: in-loop forward (see Non-goals).
- `LowerBuiltinCalls`: more than one forward of `arguments` in a
  function.
- In-place frame reuse for wrappers whose last act is the forward.
- `new` on a plain function: `_sh_ljs_create_this`, `JSObject::create`
  and the `prototype` lookup were 25% of the plain-call loop above.

## Left to the builder

- Whether the per-backend emission tests can be one shared file.
- How the test files are split, as long as every case and mutation above
  is covered and every counter expectation is exact.
- The exact wording of the `doc/JIT.md` paragraph.
