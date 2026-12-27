# Ibex Gaps Benchmark Set Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A checked-in set of micro-benchmarks, one per gap mechanism,
and a gated driver that measures them per iteration in the interpreter,
the JIT and Static Hermes native code, plus the Octane RegExp
per-statement harness of dz 01a26bb9-4981; baseline numbers for the
current `ibex-gaps` head recorded in the tracker.

**Architecture:** Each micro is a fixed-work JS file whose iteration
count sits on one marked line. The driver writes three copies (N, 2N and
3N iterations), runs each under `perf stat`, and reports the
per-iteration slope from the minimum of each count's whole-run cost, so
setup, boot and warm-up cancel out; the third count checks linearity.
Samples run only while the rest of the machine is quiet (read from
/proc/stat). A bytecode check proves each micro's kernel still contains
the operation it measures. The regex harness is the scratch one from the
issue, ported onto the same sampler, with paths as arguments, checked
outputs, and a script that sums its results by the issue's groups A-F.

**Tech Stack:** JavaScript (plain ES2020, untyped), Python 3 (standard
library only), `perf stat`, Hermes `hermes`/`hermesc`/`shermes`.

**Spec:** Task 0 of doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md
(the roadmap's Global Constraints and Measurement rules apply), the
tracker dz 01a26bb9-48c7 ("Audit of Ibex's own benchmarks": the realistic
forms) and dz 01a26bb9-4981 ("Octane RegExp, every statement measured"):
the groups.

Read the spec sections and `DESIGN-PRINCIPLES.md` (repo root) before your
task. Paths are relative to the worktree root
`/home/tmikov/work/hermes-ibex-gaps`. Never `git stash`, `git reset
--hard` or `git clean`; stage files by exact path. `GAPS` below means
`benchmarks/bench-runner/resource/test-suites/micros/gaps`.

## Global Constraints

- Location: micros, the driver and its tests in `GAPS/`; the regex
  harness in `GAPS/regexp-stmt/`. Not registered in
  `benchmarks/bench-runner/categories.py` (that runner times with
  `Date.now()`, which the audit rejected).
- Every hermes, hermesc and shermes command passes `-Xes6-block-scoping`.
- Realistic form (tracker audit): no work at script level (everything
  inside functions called from one `main()`), input values computed at
  run time rather than written as literals at the use site, objects
  created in one function and read in another, no script-level function
  used as a constant in the timed loop.
- Micro skeleton, identical in every file:
  - the repo's copyright header;
  - `if (typeof print === "undefined") globalThis.print = console.log;`
    so the same file runs under node;
  - a function named `kernel(n, ...)` with the `"noinline"` directive
    that runs `n` iterations and returns a number (Hermes inlines small
    functions, include/hermes/AST/Context.h:63; the directive keeps
    `kernel` a function of its own, test/Optimizer/noinline-directive.js);
  - `main()` builds the inputs, calls `kernel(P, ...)` 100 times as
    warm-up, then times `kernel(N, ...)` with `Date.now()`, checks the
    result and prints exactly `<name>: <ms>`;
  - `const N = <count>; // ITERATIONS` on one line inside `main`.
- Workload unit: one iteration is the unit named in the micro's README
  line (e.g. "one `a.length` read"); a micro measures one unit. Variants
  are separate files.
- Result check: inputs repeat with a period `P` (a constant in the file,
  N a multiple of P, the driver's copies keep that). Every value a
  kernel derives from its loop variable `i` uses `j = i % P` (so
  `p + j`, never `p + i`); input arrays it indexes have length exactly
  P and are indexed by `j`. `kernel` returns a checksum, and `main`
  throws `Error("<name>: got <x>, expected <y>")`
  unless it equals `(n / P) * PERIOD_SUM`, where `PERIOD_SUM` is a
  constant in the file equal to what node computes for one period. The
  warm-up result is checked the same way (n = P). So every copy is
  checked, under every engine.
- Ops check: a line `// EXPECT-LOOP-OPS: Op1 Op2:"name" ...` lists
  bytecode opcodes, each optionally with a quoted operand that must
  appear on the same line, that must appear **inside the timed loop** of
  `kernel` in `hermesc -O -Xes6-block-scoping -dump-bytecode` output:
  between a label line `Lk:` and a later jump instruction whose target
  is `Lk` (the dump's loop form: `L2:` ... `JLess L2, r0, r5`), where
  that range is an innermost loop (it contains no other such range). So
  in j7's nested loops the read must be in the element loop, not just
  the traversal loop. The
  check accepts any opcode whose name starts with the given one, so
  `GetById:"length"` matches `GetByIdShort r6, r4, 0, "length"`. This is
  how a micro proves the optimizer neither folded nor hoisted its
  mechanism.
- `boot-empty.js` is the only file without a `kernel`: it is exempt
  from the kernel, ops, warm-up, JIT-compiled and checksum checks.
- Untyped JS only: every micro must compile with `shermes -O`.
- Python: standard library only, `argparse` for every path, no path
  constants pointing into /tmp or a home directory, the copyright header
  as a `#` comment block.

## Review Focus

1. A kernel the optimizer folds, promotes to registers or inlines away:
   the ops check fails (Tasks 2-4), and the JIT-mode check that `kernel`
   was compiled (Task 1) fails if it never ran as JIT code.
2. A micro that measures setup instead of the kernel (allocation of the
   input inside the timed loop): expected, the kernel's cost per
   iteration only. Inputs are built before the timed call; the README
   names the unit.
3. A busy machine (another session's build): expected, samples are
   retried, never silently kept. Task 1's gate tests.
4. The copies (N, 2N, 3N) differ in anything but the count: expected,
   identical bytes except that number. Task 1's test.
5. A micro or regex statement whose result differs between hermes,
   shermes, node and Ibex, or that crashes: expected, the driver fails
   instead of reporting a number. Tasks 1 and 5.

---

### Task 1: The sampler and the micro driver

**Files:**
- Create: `GAPS/sampler.py`, `GAPS/run.py`, `GAPS/test_run.py`,
  `GAPS/boot-empty.js`

**Interfaces:**
- Produces, in `sampler.py` (also used by Task 5):
  - `read_proc_stat() -> tuple[int, int]`: (busy, total) jiffies from
    the aggregate `cpu` line; busy = user + nice + system + irq +
    softirq + steal (fields 1, 2, 3, 6, 7, 8), total adds idle and
    iowait.
  - `other_cores(busy_delta_jiffies: int, own_cpu_s: float, wall_s:
    float, clk_tck: int) -> float`:
    `max(0, (busy_delta_jiffies / clk_tck - own_cpu_s) / wall_s)`;
    `clk_tck` from `os.sysconf("SC_CLK_TCK")`.
  - `class Sampler(max_other_cores=1.6, retry_wait_s=2.0,
    max_retries=60, clock=..., stat_reader=..., runner=...)` whose
    `sample(cmd: list[str]) -> Sample` runs
    `perf stat -x, -e instructions,cycles <cmd>`, returns
    `Sample(instructions: int, cycles: int, stdout: str)` and raises
    `SampleError` on a non-zero exit, on stderr text other than perf's
    CSV lines, or after `max_retries` rejected samples. A rejected
    sample (other cores above the limit) prints
    `retry <label> other=<x.xx>` to stderr and is never returned. The
    clock, stat reader and runner are injectable for tests.
- Produces, in `run.py`:
  ```
  run.py --build DIR [--build DIR ...] [--mode interp|jit|native ...]
         [--rounds 5] [--json OUT] [--max-other-cores 1.6]
         [--check-ops-only] MICRO.js ...
  ```
  `--build` is a CMake build directory with `bin/hermes`, `bin/hermesc`
  and `bin/shermes`. Modes default to all three. `make_copy(src: str,
  mult: int) -> str` multiplies the number on the `// ITERATIONS` line
  and raises `ValueError` unless there is exactly one such line.
  `check_ops(build: str, micro: str) -> list[str]` returns the
  `EXPECT-LOOP-OPS` entries missing from `kernel`'s timed loop.
  `cell_stats(runs: dict[int, list[Sample]], n: int) -> dict` takes the
  samples of each multiple (1, 2, 3) and returns `ins`, `cyc` (slopes),
  `ins_spread`, `cyc_spread` and `nonlinear` as defined in Step 3.

- [ ] **Step 1: Write `test_run.py` (unittest):**
  - `make_copy`: with one marker line, only that number changes (the
    two sources differ in exactly that line); zero or two marker lines
    raise `ValueError`.
  - `cell_stats` with N-runs of instructions [100, 150] and 2N-runs
    [200, 210] and n = 1: slope 100 (the minimum per count, not the
    minimum per-round difference 60) and spread 60 (50 + 10); 3N-runs
    [300] give `nonlinear` false, [330] true.
  - `other_cores(300, 1.0, 2.0, 100)` is 1.0;
    `other_cores(100, 1.0, 1.0, 100)` is 0.0; never negative.
  - `Sampler` with a fake stat reader that reports 4 other cores for
    the first 2 samples and 0 afterwards: `sample` returns the third
    run's counts and printed two retry lines; with 4 cores always and
    `max_retries=3` it raises `SampleError`; a fake runner exiting 1
    raises `SampleError` with its stderr.
  - `check_ops` on a temporary micro whose kernel reads `o.x` in its
    loop with `EXPECT-LOOP-OPS: GetById:"x"` returns `[]`; with
    `GetById:"y"` returns `['GetById:"y"']`; with `Call` returns
    `["Call"]`; a kernel that reads `o.x` once before the loop, with
    `EXPECT-LOOP-OPS: GetById:"x"`, returns `['GetById:"x"']` (hoisted);
    a kernel with two nested loops that reads `o.x` in the outer loop
    only returns `['GetById:"x"']` (not in the innermost loop).
    Skipped unless `HERMES_GAPS_BUILD` names a build directory.
  - `run.py` on a temporary micro that throws exits non-zero with the
    micro's error text on stderr (also needs `HERMES_GAPS_BUILD`).
- [ ] **Step 2: Run `python3 -m unittest test_run` in `GAPS/`; expected:
  import failure.**
- [ ] **Step 3: Implement `sampler.py` and `run.py`.**
  - Compile per copy: `hermesc -O -Xes6-block-scoping -emit-binary -out
    X.hbc X.js`; native: `shermes -O -Xes6-block-scoping -o X.exe X.js`.
    Run: interp `hermes -Xjit=off -Xes6-block-scoping X.hbc`; jit
    `hermes -Xjit -Xes6-block-scoping X.hbc`; native `X.exe`. Native is
    skipped for `boot-empty.js`.
  - Before measuring a micro: `check_ops` must return `[]`, and in jit
    mode one run with `-Xdump-jitcode=1` must print
    `JIT successfully compiled FunctionID <id>, 'kernel'`; otherwise the
    micro fails.
  - Rounds: for r in 1..rounds, builds in an order rotated by r, and per
    build the copies N, 2N, 3N. Per cell and count, keep the minimum
    whole-run instructions and cycles over rounds (and their max-min).
    Slope = (min(2N) - min(N)) / N for instructions and cycles. Spread
    (a bound on the slope's uncertainty) = (range(N) + range(2N)) / N,
    range being max - min over rounds, for instructions and for cycles;
    both are reported. Linearity: if (min(3N) - min(2N)) / N differs
    from the slope by more than 3%, the cell is re-measured with N
    doubled, up to twice; a cell still nonlinear then fails the micro
    (exit 1). Accepted results never contain a nonlinear cell.
  - Files without the marker: whole-run numbers of the single copy.
  - Exit 1 if any micro failed (after printing the table).
- [ ] **Step 4: `boot-empty.js`: the copyright header only.**
- [ ] **Step 5: Run the unit tests with
  `HERMES_GAPS_BUILD=cmake-build-release`, and
  `run.py --build cmake-build-release --rounds 1 boot-empty.js`;
  expected: pass; one row per mode (interp, jit).**
- [ ] **Step 6: Mutations, each must fail a test:** the gate always
  accepts; `other_cores` without the `/ wall_s` division; a non-zero
  exit ignored; `cell_stats` taking the minimum of per-round differences
  instead of the difference of per-count minima.
- [ ] **Step 7: Commit.**

### Task 2: Property-read micros

**Files:** create in `GAPS/`: `getter-ta-length.js`,
`getter-ta-bytes.js`, `j7-ta-sum.js`, `getter-arraybuffer.js`,
`getter-dataview.js`, `getter-map-size.js`, `getter-set-size.js`,
`getter-user.js`, `string-length.js`, `read-poly1.js`, `read-poly2.js`,
`read-poly4.js`.

**Interfaces:** consumes `run.py`; produces these names for the
roadmap's Tasks 2, 3, 5, 6.

Every read happens in a `"noinline"` reader function that receives the
object as a parameter (so object promotion cannot see the allocation,
lib/Optimizer/Scalar/ObjectStackPromotion.cpp:37). The unit is one read
unless stated.
- `getter-ta-length.js`: `a.length` of a `Uint8Array` view at a non-zero
  offset; `EXPECT-LOOP-OPS: GetById`.
- `getter-ta-bytes.js`: one `byteLength` and one `byteOffset` read
  (unit: the pair) of a `Float64Array` view.
- `j7-ta-sum.js`: j7's shape, unit one element: `kernel(n, a)` runs
  `n / 4096` traversals `for (let i = 0; i < a.length; i++) s += a[i]`
  of the same 4096-element `Uint8Array` (P = 4096, so n is a multiple
  of 4096).
- `getter-arraybuffer.js`, `getter-dataview.js`: `byteLength` of an
  ArrayBuffer; `byteLength` of a DataView.
- `getter-map-size.js`, `getter-set-size.js`: `size` of a Map/Set with
  run-time keys.
- `getter-user.js`: `o.x` where `x` is a `get` accessor two levels up
  (`class A { get x() {...} } class B extends A {}`, `o` a `B`).
- `string-length.js`: `s.length` of run-time ASCII strings.
- `read-poly{1,2,4}.js`: j1's form, unit one object: `o.x * k + o.y * k
  + o.z * k` with one read site per property, objects of 1, 2 or 4
  shapes (different constructors) in round-robin order.

- [ ] **Step 1: Write the twelve files** to the skeleton, each with an
  `EXPECT-LOOP-OPS` line naming the read opcode(s) (`GetById` or its
  `TryGetById`/`GetByIdShort` forms as `hermesc -dump-bytecode` shows
  them).
- [ ] **Step 2: Run each under node, under hermes (via hermesc) and as
  a `shermes -O` executable; all three exit 0. Change one `PERIOD_SUM`
  to prove each engine throws, then restore it.**
- [ ] **Step 3: `run.py --check-ops-only` passes on all twelve; then
  remove the `"noinline"` from one reader and confirm the ops check or
  the result check fails (record which).**
- [ ] **Step 4: `run.py --build cmake-build-release --rounds 1` on the
  twelve: no failures, no `nonlinear` cells.**
- [ ] **Step 5: Commit.**

### Task 3: Allocation, operator, loop, call and generator micros

**Files:** create in `GAPS/`: `alloc-obj-literal.js`,
`alloc-arr-literal.js`, `alloc-closure.js`, `concat-short.js`,
`strict-eq.js`, `branch-bool.js`, `branch-typeof.js`, `loop-counted.js`,
`call-const.js`,
`gen-next.js`, `gen-forof.js`.

**Interfaces:** consumes `run.py`; produces these names for the
roadmap's Tasks 4, 7-13.

Kernels (unit one iteration of the described loop body):
- `alloc-obj-literal.js`: `{a: x, b: y, c: z, d: w}` with values from the
  loop variable and parameters, stored into `out[j & 63]` (an array
  passed in, so the object escapes); `EXPECT-LOOP-OPS` includes the
  object creation opcode `hermesc` emits for it.
- `alloc-arr-literal.js`: `[x, "b", y, z]` likewise.
- `alloc-closure.js`: creates `() => k + j` per iteration without
  calling it, stored into `out[j & 63]`; `EXPECT-LOOP-OPS: CreateClosure`.
- `concat-short.js`: `p + j` and `a + "-" + b` with short run-time
  strings, lengths summed.
- `strict-eq.js`: `===` and `!==` between pairs from a 16-value array
  (numbers incl. NaN and -0, strings with equal contents in different
  cells, objects, undefined), branch taken counted;
  `EXPECT-LOOP-OPS: JStrictEqual` (or the form emitted).
- `branch-bool.js`: `if (v)` over booleans, numbers, objects and
  strings; `EXPECT-LOOP-OPS: JmpTrue` (or `JmpFalse`, as emitted).
- `branch-typeof.js`: `if (typeof v === "number")` over the same
  values; `EXPECT-LOOP-OPS: JmpTypeOfIs` (or `TypeOfIs`, as emitted).
- `loop-counted.js`: unit one loop iteration of
  `for (let i = 0; i < n; i++) s += i & k`, `n` and `k` parameters.
- `call-const.js`: the call through a captured binding of roadmap Task
  11: `main` does `const f = makeAdder(k)` where the returned function
  has `"noinline"`, and `kernel` is a closure inside `main` that calls
  `f(j)`; `EXPECT-LOOP-OPS: Call2 LoadFromEnvironment` (`Call2`: the
  count includes `this`, test/BCGen/HBC/calln.js:13, :162). The capture
  is what keeps the frame load in the loop (roadmap Task 11). `kernel`
  is a closure here, so the warm-up and timed calls use the same closure
  object.
- `gen-next.js`: a round creates a generator that yields 7 values and
  drives it with 8 `g.next(v)` calls, the eighth returning
  `done: true`; unit one `next` call, terminal calls included (P = 8).
- `gen-forof.js`: a round creates a generator that yields 8 values and
  consumes it with `for...of`; unit one value (P = 8).

- [ ] **Step 1: Write the eleven files** to the skeleton with
  `EXPECT-LOOP-OPS` lines.
- [ ] **Step 2: node/hermes/shermes agreement and the throw check** as
  in Task 2 Step 2.
- [ ] **Step 3: Ops check, and two mutations that must fail it:** the
  `"noinline"` removed from `call-const.js`'s adder (the call
  disappears); `strict-eq.js` with the comparison replaced by the
  literal `true` (the compare disappears).
- [ ] **Step 4: `run.py --rounds 1`: no failures, no `nonlinear`.**
- [ ] **Step 5: Commit.**

### Task 4: JSON and regex micros

**Files:** create in `GAPS/`: `json-parse.js`, `json-parse-reviver.js`,
`json-stringify.js`, `json-stringify-replacer.js`,
`json-stringify-space.js`, `re-replace-template.js`,
`re-replace-callback.js`, `re-replace-named.js`, `re-scan-nomatch.js`,
`re-replace-literal.js`, `re-replace-short.js`, `re-marked.js`,
`re-exec-match.js`, `re-exec-nomatch.js`, `re-split.js`.

**Interfaces:** consumes `run.py`; produces these names for the
roadmap's Tasks 14-16 and 19.

Kernels (unit one call of the named API):
- JSON: an array of 64 records of 6-8 keys (numbers, strings, a nested
  object, an array) built at run time and stringified once in setup;
  the kernel parses it (or stringifies the parsed value), with a
  reviver that returns its value, a replacer function that returns its
  value, or `space` 2. Checksum: the result's length (stringify) or a
  sum over fields (parse).
- `re-replace-template.js`: `s.replace(/(\w+)@(\w+)/g, "$2 at $1")` on
  1 KB ASCII strings; `re-replace-callback.js`: the same with a function;
  `re-replace-named.js`: `/(?<user>\w+)@(?<host>\w+)/g` with
  `"$<host>"`. Checksum: result lengths.
- dz 01a26bb9-4981 groups:
  - A, `re-scan-nomatch.js`: Octane's `re17` (copied from
    benchmarks/octane/regexp.js:616) applied with `replace(re17, '')` to
    the 2.3 KB strings that file passes it (`s29`/`s30`, built the same
    way), which it never matches.
  - B, `re-replace-literal.js`: `s.replace(/NQ_VQ/g, '')` on a 4 KB
    string with 56 occurrences.
  - C, `re-replace-short.js`: `s.replace(/\#/g, '')` on 9-char strings
    without `#`.
  - j6 shape, `re-marked.js`: our own markdown-like kernel (headings,
    emphasis, links, code spans) applying 8-12 `replace(re, template)`
    passes over a 4 KB ASCII document; not a copy of Ibex's file.
  - D, `re-exec-match.js`: Octane's `re1` (regexp.js:477) `exec` over
    URLs; `re1` matches every string (all its parts are optional), so
    the checksum sums a capture's length. `re-exec-nomatch.js`: Octane's
    `re0` `/^ba/` (regexp.js:476) `exec` over strings not starting with
    `ba`; the checksum counts `null` results and must equal n.
  - E, `re-split.js`: `s.split(/[,;] */)` on 200-char strings.
- Copied regex literals keep a comment with their source line.
- `EXPECT-LOOP-OPS` for these names the call opcode only (the work is
  in the library).

- [ ] **Step 1: Write the fifteen files.**
- [ ] **Step 2: node/hermes/shermes agreement and the throw check.**
- [ ] **Step 3: `run.py --rounds 1`: no failures, no `nonlinear`.**
- [ ] **Step 4: Commit.**

### Task 5: The Octane RegExp per-statement harness

**Files:** create in `GAPS/regexp-stmt/`: `gen.py`, `measure.py`,
`profile_node.py` (from /tmp/claude-1000/ibex-cmp/regex-retest/stmt/,
read them first), `groups.py`, `test_regexp_stmt.py`,
`fixture/stmts.json`, `fixture/profile.json`, `fixture/results.json`.

**Interfaces:**
- Consumes: `sampler.py` (Task 1), imported by path from `GAPS/`.
- Produces:
  - `gen.py --out DIR [--octane PATH]` (default: the repo's
    `benchmarks/octane/regexp.js`, found from the script's location)
    copies the source to `DIR/regexp.js` and writes `DIR/stmts.json`.
    Every later step reads `DIR/regexp.js`, never the original, so all
    passes use the same input.
  - `profile_node.py --dir DIR` writes `DIR/profile.json`, including
    each statement's checksum (the `OK <sum>` value node prints) as the
    expected output.
  - `measure.py --dir DIR --hermes-bin DIR [--ibex-bin DIR]
    [--rounds 5] pass1|pass2`. Compilation may run in parallel;
    every measured run (pass1's calibration included) runs serially
    through `Sampler` (gate, retries, failures), since parallel runs
    would count each other as load. pass2 runs `rounds` rounds, the
    engines' order rotated per round. Per statement and engine it
    stores, for cycles and instructions, the cost per loop
    `(min(run) - min(setup)) / R` and the spread
    `(range(run) + range(setup)) / R`. Each run must exit 0 and print
    `OK <sum>` with `<sum>` equal to `R` times the statement's one-loop
    checksum from `profile.json` (the generated code accumulates over
    all R repetitions); the setup-only file must print `OK 0`. Otherwise
    `measure.py` exits 1 naming the statement and engine. Without
    `--ibex-bin` it measures Hermes only and writes no `i_*` fields.
  - `groups.py --dir DIR` prints one row per group A-F and a total:
    count, Hermes Mcyc, Ibex Mcyc (when present), H/I.
    `classify(stmt: dict, prof: dict) -> str` is importable and raises
    `ValueError` for a statement no rule matches.
- Group rule (reproduces the issue's table exactly on the 2026-12-16
  data): a statement containing `.replace(` is A if it names `re17`,
  else B if its profile's mean subject length (`len / calls`) is over
  1000, else C; otherwise D if it contains `Exec(` or `.exec(`, E if it
  contains `.split(`, F if it contains `.match(`, `.test(` or
  `.search(`.
- The fixture: 13 statements taken from the 2026-12-16 data (both A
  statements, the four B statements, two C, two D, two E, one F) with
  their profile and results entries, so the expected per-group sums are
  derivable by hand; the test states them.

- [ ] **Step 1: Write `test_regexp_stmt.py`:**
  - `classify` on each fixture statement gives its group; on a
    statement like `sum += foo(x);` raises `ValueError`.
  - `groups.py --dir fixture` prints counts 2, 4, 2, 2, 2, 1 and the
    per-group Hermes and Ibex sums computed in the test from the
    fixture's numbers by hand (literal constants in the test).
  - `measure.py` with `--hermes-bin` pointing at a temporary directory
    whose `hermes` and `hermesc` are scripts (hermesc copies its input;
    hermes prints `OK 0` for the setup-only file and, for a statement,
    a value the test controls), on a one-statement directory whose
    one-loop checksum is k = 3 and R > 1: succeeds when the fake prints
    `OK <3R>`; exits 1 naming the statement when it prints `OK 3`.
    (`perf` must be on PATH; skip otherwise.)
- [ ] **Step 2: Run it; expected: import failure.**
- [ ] **Step 3: Port the three scripts and write `groups.py`.**
- [ ] **Step 4: Tests pass. `gen.py --out <tmpdir>` prints
  `1233 statements`.** If /tmp/claude-1000/ibex-cmp/regex-retest/stmt/
  still exists, also run `groups.py` on it and check the issue's table
  (counts 2, 4, 706, 484, 34, 3; Hermes Mcyc 24.70, 7.31, 9.34, 13.88,
  0.82, 0.05; total 56.09); record the result in the commit message.
- [ ] **Step 5: Mutations, each must fail a test:** the B threshold set
  to 10000; the checksum comparison removed.
- [ ] **Step 6: Commit.**

### Task 6: README, baseline and tracker

**Files:**
- Create: `GAPS/README.md`
- Modify: `dz/issues/01a26bb9-48c7-7328-b0e0-e09ad3674b8b.md` (with
  `dz comment`, not by hand)

- [ ] **Step 1: README:** one line per micro: name, unit, mechanism, the
  dz issue and roadmap task it serves; how to run `run.py` and the regex
  harness; the realistic-form rules and the skeleton from Global
  Constraints.
- [ ] **Step 2: Baseline (run by the controller in the background, it
  takes over an hour):** `run.py --build cmake-build-release --rounds 5
  --json <scratch>/baseline.json` on all micros, all modes. The build is
  at the plan's base commit plus only these benchmark files.
- [ ] **Step 3: Record in the tracker** with `dz comment 01a26bb9-48c7`:
  the build (Release HV64, clang, `-Xes6-block-scoping`, the base's
  static_h commit) and the table: instructions and cycles per
  iteration with both spreads, per mode.
- [ ] **Step 4: Commit** the README and the tracker issue.
