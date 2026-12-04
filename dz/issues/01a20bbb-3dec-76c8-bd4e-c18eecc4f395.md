---
id: 01a20bbb-3dec-76c8-bd4e-c18eecc4f395
title: "React benchmarks: remaining costs after the 2026-11-23 changes"
type: task
status: open
resolution: null
component: jit
assignee: null
created: 2026-11-24T04:05:50.188Z
creator: Tzvetan Mikov <tmikov@gmail.com>
---

What the React benchmarks (~/work/react-benchmarks) still spend their
time on after the seven commits of x86-jit-perf, for whoever looks for the
next improvement. x86-64 Release, HV64, JIT, from bytecode; self time as a
share of all samples, from the jitdump (memory
reference_jit_profile_attribution). "draw" is draw with three times the
steps and "relay-feed" is relay-feed run 15 times in one process, so that
each runs about 4 s; neither variant is in the benchmark directory.

JIT code is 47% of pixel-grid-small, 62% of draw and 29% of relay-feed:
- GetById: 10.7% / 18.0% / 10.8%. Most of it is the object check and the
  load of the class, i.e. the first touch of the object. Not broken down
  further.
- PutById: 7.0% / 8.6% / 3.3%.
- Function entry (the two stack checks and the frame fill): 5.6% / 7.3% /
  3.7%. The frame is filled 16 bytes per store on x86-64.
- The calls (Call, Call2, Call3 and the slow path of CallImpl): about 7% /
  6% / 2%.
- bit_and and bit_or on numbers of unknown type: 1.3% of pixel-grid-small,
  3.9% of draw, 2.0% of relay-feed.
- JStrictEqual and JStrictNotEqual: 1.9% / 2.8% / 1.7% after "JIT: compare
  non-numbers as bits first in JStrictEqual and JStrictNotEqual" (6.9% of
  draw before).
  StrictEq and StrictNeq, the value forms, still compare as doubles first:
  0.7% of draw.
- Slow paths of GetById, PutById and the ByVal tiers are emitted in line,
  so the fast path jumps over them; the newer tiers use the out-of-line
  slow path list.
- JmpTrue and JmpFalse inline cost 3% of code size for about 1% of speed;
  the sequence could be shorter.

Runtime:
- getNamedDescriptorUnsafe: 3.6% / 1.6% / 2.0%, from GetById sites that
  reach the plain helper and from IteratorBegin.
- Object.prototype.hasOwnProperty: 1.6% of pixel-grid-small, 0.6% of draw.
- _sh_ljs_define_own_in_dense_array: 1.5% / 1.0%, a helper call per array
  literal element.
- for-in (_sh_ljs_get_next_pname_rjs): 1.4% of pixel-grid-small.
- Computed property access (putComputedWithReceiver_RJS,
  getComputedWithReceiver_RJS, getComputedPrimitiveDescriptor): about 2.5%
  of pixel-grid-small and 2.7% of relay-feed.
- NativeFunction::_jitCallImpl: about 1% of pixel-grid-small and of draw.
- Object.keys after "VM: fill Object.keys in getOwnPropertyKeys from the
  hidden class in one pass": getOwnPropertyKeys 1.2% of draw and JSArray
  creation 1.4% (shared with other arrays), from 5.4%.
- String.prototype.concat (template literals): 0.6% of draw.

GC (not looked into): incrementalMark 4.3% / 2.4% / 19.0%,
scanDirtyCardsForSegment 6.3% / 2.2% / 6.1%, and evacuation and sweeping
another 7% of pixel-grid-small and relay-feed. On relay-feed run 15 times
the collector is the largest single cost.

Octane, from the same session: RayTrace spends about 13% in
`this.initialize.apply(this, arguments)` (hermesBuiltinApplyArguments,
JSFunction::_callImpl with its setjmp), which the JIT does not see, and
4.6% in _sh_ljs_create_this.

## Log

- 2026-11-24T04:05:50.188Z  Tzvetan Mikov <tmikov@gmail.com>  created
- 2026-11-24T19:39:25.697Z  Tzvetan Mikov <tmikov@gmail.com>  comment
    The RayTrace apply item is done by this work: JIT code now forwards
    the caller's arguments through _jit_forward_arguments instead of
    hermesBuiltinApplyArguments. Measured on x86-64 Release, JIT, from
    bytecode, medians of 9, parent f70e901c1 against the new build:

    raytrace HV64: parent 14356, new 16929, ratio 1.179
    raytrace HV32: parent 11793, new 13394, ratio 1.136

    No other Octane or React benchmark moved outside its run-to-run
    spread (21 checked per heap mode, none outside).

    Follow-ups filed:
    01a20f11-e9e2-73be-8afa-d2509ed0ea96 Interpreter: make CallBuiltin applyArguments an in-loop call
    01a20f11-e9f4-7198-9466-e24efcee8070 LowerBuiltinCalls: lower f.apply(x, arguments) when arguments has more than one user
    01a20f11-ea06-751d-ba9a-49c54b9d2697 JIT: run a forward's target on the wrapper's own incoming arguments
    01a20f11-ea1a-7749-a1a8-db15365e9477 JIT: reduce the cost of new on a plain function
