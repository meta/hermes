# Ibex gap micro-benchmarks

Micro-benchmarks for the interpreter gaps against Ibex, one file per
mechanism, plus the Octane RegExp per-statement harness. They serve the
tasks of doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md and the dz
issues behind them (full ids are `01a26bb9-<hex>`, for example
`dz show 01a26bb9-48d9`). The tracker is 01a26bb9-48c7. These files are
not registered in `benchmarks/bench-runner/categories.py`: that runner
times with `Date.now()`, which the audit rejected. `run.py` here counts
instructions and cycles instead.

Every file also runs under node (`node <file>.js`) and must compile with
`shermes -O` (untyped). Every hermes, hermesc and shermes command passes
`-Xes6-block-scoping`.

## The micros

One iteration is the unit in the "Unit" column. A micro measures one
unit; variants are separate files. "Task" is the roadmap task number; 4912
is the closure hidden-class fix (Task 1, done), kept as a regression
guard.

| Micro | Unit (one iteration) | Mechanism | dz issue | Task |
|---|---|---|---|---|
| getter-ta-length | `a.length` of a Uint8Array view at a non-zero offset | intrinsic typed-array getter | 01a26bb9-48d9 | 2, 3 |
| getter-ta-bytes | `byteLength` plus `byteOffset` of a Float64Array view | intrinsic typed-array getters | 01a26bb9-48d9 | 2, 3 |
| getter-arraybuffer | `byteLength` of an ArrayBuffer | intrinsic getter | 01a26bb9-48d9 | 2, 3 |
| getter-dataview | `byteLength` of a DataView | intrinsic getter | 01a26bb9-48d9 | 2, 3 |
| getter-map-size | `size` of a Map | intrinsic getter | 01a26bb9-48d9 | 2, 3 |
| getter-set-size | `size` of a Set | intrinsic getter | 01a26bb9-48d9 | 2, 3 |
| string-length | `s.length` of a run-time ASCII string | string length read | 01a26bb9-48d9 | 2, 3 |
| j7-ta-sum | one element of `for (i < a.length) s += a[i]` over a 4096-element Uint8Array | `.length` in the loop test plus element read | 01a26bb9-48d9 | 2, 3 |
| getter-user | `o.x`, `x` a `get` accessor two prototype levels up | user getter through a prototype chain | 01a26bb9-48d9, 01a26bb9-4923 | 6 |
| read-poly1 | `o.x*k + o.y*k + o.z*k` on one object, 1 shape round-robin | GetById read cache, monomorphic | 01a26bb9-48eb | 5 |
| read-poly2 | same, 2 shapes round-robin | GetById read cache, polymorphic | 01a26bb9-48eb | 5 |
| read-poly4 | same, 4 shapes round-robin | GetById read cache, polymorphic | 01a26bb9-48eb | 5 |
| branch-bool | `if (vals[j])` over booleans, numbers, objects, strings | truthiness test and branch | 01a26bb9-48ff, 01a26bb9-4935 | 4 |
| branch-typeof | `if (typeof vals[j] === "number")` over the same mix | typeof test and branch | 01a26bb9-48ff, 01a26bb9-4935 | 4 |
| strict-eq | pair `a[j] === b[j]` and `a[j] !== b[j]`, taken branches counted | strict equality branches | 01a26bb9-48ff, 01a26bb9-4935 | 4 |
| concat-short | two short concatenations `pa[j] + j` and `pa[j] + "-" + pb[j]`, lengths summed | short string Add | 01a26bb9-48ff, 01a26bb9-4935 | 7 |
| concat-utf16-ascii | two concatenations `pa[j] + j` and `pa[j] + "-" + pb[j]`, `pa` UTF-16, lengths summed | short string Add, UTF-16 + ASCII | 01a26bb9-48ff, 01a26bb9-4935 | 7 |
| alloc-obj-literal | `{a: j, b: y, c: z, d: w}` stored into `out[j]` | object literal creation | 01a26bb9-48ff, 01a26bb9-4935, 01a26bb9-4923 | 8 |
| alloc-arr-literal | `[j, "b", y, z]` stored into `out[j]` | array literal creation | 01a26bb9-48ff | 9 |
| alloc-closure | a closure `() => k + j` plus its per-iteration environment, stored, not called (the loop also does CreateEnvironment and a store, because of the per-iteration binding of `j`) | closure allocation (guard for 4912) | 01a26bb9-48ff, 01a26bb9-4912 | 1 (done) |
| call-const | call `f(j)` of a captured const closure | call through a captured const binding | 01a26bb9-4949 | 11 |
| loop-counted | `for (i < n) s += i & k`, k = 63 | counted loop dispatch | 01a26bb9-4949 | 13 |
| gen-next | `g.next(j)` on a generator yielding 7 values (8th call terminal, P = 8) | generator resume through `next` | 01a26bb9-4923 | 6, 12 |
| gen-forof | one value of an 8-value generator consumed by `for...of` (P = 8) | generator resume through the iterator protocol | 01a26bb9-4923 | 12 |
| json-parse | `JSON.parse` of a 64-record array (about 9 KB) | key interning and parse | 01a26bb9-4935 | 14 |
| json-parse-reviver | same, with an identity reviver | parse plus reviver walk | 01a26bb9-4935 | 14 |
| json-parse-small | `JSON.parse` of a single 4-key object (no nested objects) | JSON.parse key prediction: below the size threshold | 01a26bb9-4935 | 14 |
| json-parse-unique | `JSON.parse` of a 64-record array whose keys differ at every slot from the previous record's | JSON.parse key prediction: never eligible (no repeated shape), no rows | 01a26bb9-4935 | 14 |
| json-parse-2rec | `JSON.parse` of `[{"a":1,"b":2},{"a":3,"b":4}]` | JSON.parse key prediction: below the size threshold | 01a26bb9-4935 | 14 |
| json-parse-nested-small | `JSON.parse` of `{"type":"evt","payload":{"id":1},"seq":3}` | JSON.parse key prediction: below the size threshold | 01a26bb9-4935 | 14 |
| json-parse-2rec-long | `JSON.parse` of two records with long string values (about 300 code units) | JSON.parse key prediction: eligible only after the last record closes, no rows | 01a26bb9-4935 | 14 |
| json-parse-sparse | `JSON.parse` of one object of about 400 code units, nested objects at three depths, no repeated key | JSON.parse key prediction: never eligible (no repeated shape), no rows | 01a26bb9-4935 | 14 |
| json-stringify | `JSON.stringify` of a 64-record array; checksum is the result length | stringify, output buffer | 01a26bb9-4935 | 15 |
| json-stringify-replacer | same, with an identity replacer function | stringify plus replacer calls | 01a26bb9-4935 | 15 |
| json-stringify-space | same, with space 2 | stringify with indentation | 01a26bb9-4935 | 15 |
| re-scan-nomatch | `s.replace(re17, '')` on a 2.3 KB string it never matches (Octane re17) | scan with no required literal: group A | 01a26bb9-4981 | 19 |
| re-replace-literal | `s.replace(/NQ_VQ/g, '')` on a 4 KB string with 56 occurrences | literal global replace: group B | 01a26bb9-4981 | 16, 19 |
| re-replace-short | `s.replace(/\#/g, '')` on a 9-character string without `#` | replace on a short subject: group C | 01a26bb9-4981 | 16 |
| re-marked | ten `replace(re, template)` passes over a 4 KB markdown document (j6 shape); checksum is the result length | marked-style replace chain | 01a26bb9-4981 | 16, 19 |
| re-exec-match | `re1.exec(s)` (Octane re1) on a URL it matches; checksum is the length of capture 7 | exec with a match: group D guard | 01a26bb9-4981 | 16, 19 |
| re-exec-nomatch | `/^ba/.exec(s)` (Octane re0) on a string not starting with `ba`; checksum counts null results | exec without a match: group D guard | 01a26bb9-4981 | 16, 19 |
| re-split | `s.split(/[,;] */)` on a 200-character string; checksum is the result length | split: group E guard | 01a26bb9-4981 | 16, 19 |
| re-replace-template | `s.replace(/(\w+)@(\w+)/g, "$2 at $1")` on a 1 KB ASCII string; checksum is the result length | replace with a template | 01a26bb9-4981 | 16 |
| re-replace-callback | `s.replace(/(\w+)@(\w+)/g, fn)` on a 1 KB ASCII string | replace with a function replacer | 01a26bb9-4981 | 16 |
| re-replace-named | `s.replace(/(?<user>\w+)@(?<host>\w+)/g, "$<host>")` on a 1 KB ASCII string | replace with named groups | 01a26bb9-4981 | 16 |
| boot-empty | an empty script, whole run | runtime create and teardown | 01a26bb9-495c | 17, 18 |

Groups A-F are those of dz 01a26bb9-4981 (Octane RegExp per statement):
A the scan with no match (re17), B large subjects, C small subjects,
D exec, E split, F match, test and search. The roadmap's Task 16 and 19
report sums of those groups from the harness below.

`boot-empty.js` is the only file without a `kernel` and without an
`// ITERATIONS` marker; it says so with a `// WHOLE-RUN` line. It is
measured whole (no N/2N/3N copies, no native mode) and is exempt from the
kernel, ops, JIT and checksum checks. Its numbers are whole-run
instructions and cycles, not per-iteration slopes. Whole-run needs that
explicit line and no kernel: a file with neither a `kernel` nor
`// WHOLE-RUN` fails (a typo in `function kernel` cannot turn a micro into
a boot run). Any other file must have a `kernel`, one marker and an
`EXPECT-LOOP-OPS` line, or `run.py` fails it.

`ins/iter` includes the loop scaffold (index, modulo, element load, add,
compare-branch) as well as the mechanism. Compare engines or builds on the
same micro, not one micro with another.

## run.py: per-iteration cost

```
python3 run.py --build BUILD [--build BUILD2 ...] [--mode interp|jit|native]
               [--rounds 5] [--json OUT.json] [--max-other-cores 1.6]
               [--max-retries 900] [--check-ops-only] MICRO.js [MICRO.js ...]
```

- `--build` (required, repeatable) is a CMake build directory containing
  `bin/hermes`, `bin/hermesc` and `bin/shermes`. Several builds are
  compared in one run; their order is rotated per round.
- `--mode` (repeatable) picks `interp` (`hermes -Xjit=off`), `jit`
  (`hermes -Xjit`) or `native` (`shermes -O`, run as an executable).
  Default: all three.
- `--rounds` is the number of samples per copy (default 5).
- `--json` also writes the rows to a file.
- `--max-other-cores` is the busiest the rest of the machine may be
  (default 1.6 cores) for a sample to be kept.
- `--max-retries` is how many busy-machine retries (2 s apart) one sample
  may take before the run fails (default 900, 30 minutes: enough to wait
  out a build; each retry prints a `retry ...` line).
- `--check-ops-only` runs only the bytecode ops check and exits.

Each micro marks its iteration count on one line,
`const N = <count>; // ITERATIONS`. The driver writes copies that differ
only in that number (N, 2N and 3N), compiles them, and runs each under
`perf stat`. It reports, per micro, build and mode:

- instructions and cycles per iteration: the slope between the N and 2N
  copies, `(min(2N) - min(N)) / N`, so boot, setup and warm-up cancel;
- `ins_spread` and `cyc_spread`: `(range(N) + range(2N)) / N` over the
  rounds;
- linearity: the 3N copy must agree with the N-to-2N slope within 3% on
  instructions. A failure doubles the counts (at most twice) and retries,
  then fails the micro. Cycles are only flagged, in the `cyc_nonlinear`
  column, never rejected.

`perf` must be on PATH; without it the driver prints an error and exits 1.

The quiet-machine gate (`sampler.py`) reads `/proc/stat` before and after
each sample, subtracts the sample's own CPU time, and discards and
retries the sample while the rest of the machine used more than
`--max-other-cores` cores (retry every 2 s, at most `--max-retries`
times, then the run fails). Do not start builds or other benchmarks while it runs.

Checks done before measuring (a failure prints `FAIL <micro>: ...` and
the exit status is 1; nothing is reported silently):

- Ops: each opcode in the file's `// EXPECT-LOOP-OPS:` line must appear
  inside an innermost loop of `kernel` in
  `hermesc -O -Xes6-block-scoping -dump-bytecode`. An entry may carry a
  quoted operand (`GetById:"length"`) that must be on the same line. An
  entry matches an opcode equal to it or equal to it plus `Short` or
  `Long`: `GetById` matches `GetByIdShort` and `GetByIdLong`, but `Add`
  does not match `AddN` and `Call` does not match `Call2`, so name the
  exact call opcode. This proves the optimizer neither folded nor hoisted
  the mechanism.
- JIT: in `jit` mode, `-Xdump-jitcode=1` must show `kernel` compiled.
- Checksums: every copy, and the 100 warm-up calls, throw
  `Error("<name>: got <x>, expected <y>")` unless the result equals
  `(n / P) * PERIOD_SUM`; the driver fails on a non-zero exit. Every
  run's output is also checked, kept or discarded as busy: the last line
  must be `<name>: <ms>`.

The rounds rotate the builds, for marked and whole-run micros alike, so
a build is not always sampled first.

`test_run.py` has the driver's unit tests (`python3 -m unittest`).

## regexp-stmt: Octane RegExp per statement

`regexp-stmt/` measures each statement of Octane's `regexp.js` run blocks
(1233 of them) on its own, as in dz 01a26bb9-4981. All steps take a
working directory `DIR`; every later step reads `DIR/regexp.js`, never
the original. Needs node, and `perf`. Hermes runs with `-Xjit=off
-Xes6-block-scoping` (the interpreter); measured runs go through the shared
sampler (`sampler.py`): serial, each waiting for a quiet machine. Run them in this order (from this
directory):

```
python3 regexp-stmt/gen.py --out DIR [--octane PATH]
python3 regexp-stmt/profile_node.py --dir DIR [--jobs 8]
python3 regexp-stmt/measure.py --dir DIR --hermes-bin BIN [--ibex-bin IBEX]
        [--rounds 5] [--jobs 8] [--max-other-cores 1.6]
        [--max-retries 900] pass1
python3 regexp-stmt/measure.py ... pass2
python3 regexp-stmt/groups.py --dir DIR
```

1. `gen.py` copies `--octane` (default: the repo's
   `benchmarks/octane/regexp.js`) to `DIR/regexp.js` and writes
   `DIR/stmts.json`, one entry per statement.
2. `profile_node.py` runs every statement in node with `exec`
   instrumented and writes `DIR/profile.json`: call counts, matches,
   subject lengths and the statement's expected checksum. This run is for
   classification and checksums only, never timing.
3. `measure.py pass1` runs each statement five times on Hermes
   (instructions only) to estimate its cost per repetition; writes
   `DIR/pass1.json` after every statement (pass2 refuses an incomplete
   file). With `--ibex-bin` it calibrates both engines.
4. `measure.py pass2` chooses a repetition count R so each engine does at least
   about 150 million instructions of statement work (R is the larger of
   the two engines' choices, capped at 200000), compiles for the engines
   in parallel (`--jobs`), then measures serially, `--rounds` rounds with
   the engine order rotated, through the quiet-machine gate. Per statement
   and engine it stores cycles and instructions per loop,
   `(min(run) - min(setup)) / R`, with spreads; writes
   `DIR/results.json` after every round, from the rounds done so far. Each run must exit 0 and print `OK <sum>` with sum
   equal to R times the statement's checksum, otherwise the exit status
   is 1 and the message names the statement and engine. The check applies
   to every run, including those the quiet-machine gate discards. A
   statement that does not add to `sum` itself (160, 161 and 446 only
   call `.match()`) is generated as `sum += __chk(EXPR);`, where `__chk`
   maps null to 0, booleans to 0 or 1, numbers to themselves and strings
   and arrays to their length. pass2 over all
   1233 statements takes hours: run it in the background on an otherwise
   idle machine.
5. `groups.py` sums `results.json` by group A-F (classification rule in
   `classify()`), printing statement count, Hermes and Ibex megacycles, H/I and, per
   engine, how many statements are unresolved (cost not above its
   spread; still summed, so such a group's total is noisy); the Ibex columns appear only when `--ibex-bin` was given to
   measure.py (`ibex3` and `ibex3c` in that directory). `--hermes-bin`
   is the directory holding `hermes` and `hermesc`.

`--max-retries` (default 900, 2 s apart) applies to both passes: a busy
spell shorter than 30 minutes is waited out instead of failing the run.

`regexp-stmt/fixture/` holds a small stmts/profile/results set and
`test_regexp_stmt.py` tests the harness against it.

## Adding a micro

Realistic form (from the tracker audit, 01a26bb9-48c7):

- no work at script level: everything inside functions called from one
  `main()`; `kernel` reads script-level constants such as `P` into a local
  (`const p = P;`) before its loop, so the timed loop has no frame load;
  What stays in the timed loop on purpose: call-const's load of the
  captured `f`, and the json micros' lookup of the global `JSON` (part of
  `JSON.parse(...)`);
- input values computed at run time, not literals at the use site;
- objects created in one function and read in another;
- no script-level function used as a constant in the timed loop.

Skeleton, identical in every file:

- the repo's copyright header;
- `if (typeof print === "undefined") globalThis.print = console.log;`
  so the file also runs under node;
- `function kernel(n, ...)` with the `"noinline"` directive, running `n`
  iterations and returning a number (Hermes inlines small functions; the
  directive keeps `kernel` a function of its own);
- `main()` builds the inputs, calls `kernel(P, ...)` 100 times as
  warm-up, times `kernel(N, ...)` with `Date.now()`, checks the result
  and prints exactly `<name>: <ms>`;
- `const N = <count>; // ITERATIONS` on one line inside `main`.

Result check: inputs repeat with period `P` (a constant in the file; N a
multiple of P). Every value derived from the loop variable `i` uses
`j = i % P`; input arrays that are indexed have length exactly P and are
indexed by `j`. `kernel` returns a checksum, and `main` throws
`Error("<name>: got <x>, expected <y>")` unless it equals
`(n / P) * PERIOD_SUM`, a constant equal to what node computes for one
period. The warm-up result is checked the same way (n = P).

Ops check: add a line `// EXPECT-LOOP-OPS: Op1 Op2:"name" ...` naming the
opcodes (and optional quoted operands) that must be in the timed
innermost loop of `kernel`, as described under run.py. Name the unit in
the table above, the dz issue and the roadmap task. Check with
`run.py --check-ops-only --build BUILD file.js`, then run under node,
`hermes` and `shermes -O`.
