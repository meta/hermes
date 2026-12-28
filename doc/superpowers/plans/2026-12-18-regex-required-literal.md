# Regex Required-Literal Prefilter Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** an unanchored, non-sticky regex search rejects its input
before running the matcher when the input lacks an ASCII literal that
every match must contain.

**Architecture:** At regex compile time a per-node analysis, built like
the start-set analysis (`Node::addStartSet`), finds the best literal
every match consumes; `compile()` stores it in `RegexBytecodeHeader`.
`searchWithBytecodeImpl` searches the input for it once per search
(memchr on its rarest byte, then a compare) and returns `NoMatch` when
it is absent. The bytecode dump prints it. `BYTECODE_VERSION` is not
bumped (it is bumped once per release).

**Tech Stack:** C++17 (include/hermes/Regex, lib/Regex), GTest
(unittests/Support/RegexTest.cpp), lit.

**Spec:** doc/superpowers/plans/2026-12-12-ibex-gaps-roadmap.md, section
"### Task 19: Required-literal prefilter in the regex engine" (read it in
full). Issue: dz 01a26bb9-4981. Precedent: the start filter, "Regex: Skip
start positions that cannot begin a match" (on static_h, 01f31d748):
same header, same analysis shape, same differential test.

Read the spec section and `DESIGN-PRINCIPLES.md` before your task.
Paths are relative to `/home/tmikov/work/hermes-ibex-gaps`. Never `git
stash`, `git reset --hard` or `git clean`; stage files by exact path;
never push.

## Decisions taken here (narrowing the spec)

- **ASCII-only literal.** A literal is built only from ASCII code units
  (< 0x80); a non-ASCII character ends a run. Then the 8-bit and 16-bit
  inputs compare unit values the same way, including the char path's
  raw UTF-8 input (the start filter commit documents that case), and no
  surrogate or code point question arises.
- **No literal when the regex is case-insensitive** (the global `i`
  flag), as the spec says.
- **Header field, fixed size.** `RegexBytecodeHeader` (packed, 24 bytes,
  include/hermes/Regex/RegexBytecode.h:286-315) gains
  `uint8_t requiredLength` (0 = none, at most 16), `uint8_t
  requiredRareIndex` (index of the rarest unit in the literal) and
  `char required[16]`: 42 bytes. Instruction offsets exclude the header
  (`RegexBytecodeStream::currentOffset`, :409-413), so no jump moves.
- **The optional "start at p - W" step of the spec is not done.**
- **No version bump, no sandbox regeneration.** The bytecode version is
  bumped once per release, not per change; the API tests that run
  bytecode from the linked compiler leave out the sandbox runtime
  (unittests/API/APITest.cpp:456-461, `HermesRuntimeBytecodeTest`).

## The analysis

Each node answers, for the input it consumes on every match:
- **Exact(s):** it always consumes exactly the ASCII string `s`:
  a case-sensitive `MatchCharNode` whose code points are all ASCII; a
  case-sensitive `BracketNode` that matches exactly one ASCII unit; a
  `MarkedSubexpressionNode` whose contents are, after dropping
  zero-width nodes, all Exact (the concatenation).
- **ZeroWidth:** it consumes nothing: `EmptyNode`, `GoalNode`, anchors,
  `WordBoundaryNode`, every `LookaroundNode` (its contents are not
  analysed: a lookbehind may read before the search start, and a
  lookahead consumes nothing).
- **Contains(s):** every match of the node consumes input containing
  `s`: a `LoopNode` with `min >= 1` gives its body's best literal; an
  `AlternationNode` gives a literal only when every alternative's best
  literal is the same string; a non-Exact `MarkedSubexpressionNode`
  gives its contents' best.
- **Nothing:** everything else (`MatchAnyNode`, other brackets,
  `BackRefNode`, `StringSetNode`, non-ASCII or case-insensitive chars,
  loops with `min == 0`), and the base class (`Node`), so a node type
  that does not override the method loses the prefilter, not matches.

A case-sensitive `MatchCharNode` that mixes ASCII and non-ASCII code
points (the optimizer merges adjacent characters whatever they are,
RegexNode.h:884, :1621) is read as its sequence of characters: each
ASCII character extends the current run and each non-ASCII character
ends it, so `abc\u00e9de` yields the runs `abc` and `de`.

A node list is scanned left to right: consecutive Exact nodes
concatenate into a run; ZeroWidth nodes neither break nor extend it;
any other node ends the run. The candidates are every run and every
Contains literal. The best is the longest; ties go to the one whose
rarest unit is rarer by a fixed 128-entry rank table (lower rank =
rarer; documented in the code: uppercase letters, digits and
punctuation rarer than lowercase letters and space). A candidate longer
than 16 units is cut to the 16-unit window that contains its rarest
unit (any substring of a required literal is required). Depth beyond
`kMaxStartSetDepth` (RegexNode.h:62) answers Nothing.

## Global Constraints

- No observable behaviour change: every search returns what it returns
  today, on UTF-16, ASCII and raw byte inputs, at every start index,
  except a search that today exhausts the matcher's resources (stack
  overflow, a JS `RangeError`, Executor.cpp:467, JSRegExp.cpp:337) may
  now return no match when the literal is absent (the start filter has
  the same exception; its differential test skips such baselines,
  RegexTest.cpp:1414-1420).
- The prefilter runs only when the search tries several positions: not
  for `matchOnlyAtStart` (sticky) nor `MatchConstraintAnchoredAtStart`
  (`onlyAtStart`, Executor.cpp:1755-1756), nor inside lookarounds.
- The literal is searched in `[start, length)`; a literal ending at
  `length` must be found.
- `BYTECODE_VERSION` stays unchanged
  (include/hermes/BCGen/HBC/BytecodeVersion.h:23).
- Every hermes, hermesc and shermes command passes
  `-Xes6-block-scoping`.
- Code style per CLAUDE.md: 80 columns, doc comments on every
  declaration, copyright header on new files.
- Unit tests: `cmake --build cmake-build-asan --target HermesSupportTests`
  (check the target name in unittests/Support/CMakeLists.txt), then the
  binary with `--gtest_filter=Regex*`. Lit:
  `/tmp/claude-1000/ibexgaps/lit.sh <build> <tests>`, RUN lines one at a
  time for mutations.

## Review Focus

1. A literal that occurs only inside the match, first at the very end of
   the input, or overlapping a failed earlier attempt: the search must
   still match. Task 2 tests.
2. A lookbehind reading before `lastIndex` with the literal inside the
   lookbehind: no literal is taken from it. Task 1 and Task 2 tests.
3. Sticky searches: unchanged results and no prefilter (counter stays
   0). Task 2 counter test.
4. Raw byte input (units >= 0x80) on the char path: unchanged results.
   Task 2 differential test.
5. Loops with `min == 0` and alternations without a common literal give
   no literal. Task 1 tests.

---

### Task 1: The analysis, the header field and the dump

**Files:**
- Modify: `include/hermes/Regex/RegexNode.h` (the per-node method and
  the list scan, next to `addStartSet` / `addStartSetForList` :185, :1589),
  `include/hermes/Regex/Regex.h` (compute it in `parseWithBackRefLimit`
  next to the start set, :408-416; write it in `compile()`, :164-182),
  `include/hermes/Regex/RegexBytecode.h` (the header fields, the
  `static_assert` to 42), `lib/Regex/RegexSerialization.cpp` (dump line
  after `StartSet:`, :355), `unittests/Support/RegexTest.cpp`,
  `test/hermes/regexp_bytecode.js`
  (its checks that expect an instruction right after `StartSet:`, e.g.
  :54 and :153, gain the `RequiredLiteral:` line; update every dump
  expectation the new line reaches, deriving each literal by the rules).
- Create: `test/Regex/required-literal-dump.js` (create the directory's
  lit config only if test/Regex does not exist; otherwise put the test in
  test/hermes/ next to regexp_bytecode.js).

**Interfaces:**
- Produces: header fields `requiredLength`, `requiredRareIndex`,
  `required[16]`; dump line `  RequiredLiteral: "<literal>"` (non-
  printable units as `\xHH`, `"` and `\` escaped) printed only when
  `requiredLength > 0`.

- [ ] **Step 1: Unit tests** (`TEST(Regex, RequiredLiteral...)`),
  compiling each pattern and reading the header: re17
  (`(^|[^\\])\"\\\/Qngr\((-?[0-9]+)\)\\\/\"`, flags `g`) gives
  `"\/Qngr(`; `a(bc)d` gives `abcd`; `x(?:abc)+y` gives `abc`;
  `(?:ab)*c` gives `c`; `x*` none; `abc|abd` none; `(?:foo|foo)xy`
  gives `foo` (the alternation is Contains `foo`, longer than the run
  `xy`); `/abc/i` none; `/(?i:abc)/` none (per-node case-insensitive);
  `/(?-i:abc)/i` none (the global `i` flag); `(?<=abcd)x` gives
  `x`; `(?=abcd)x` gives `x`; `(a)\1bcd` gives `bcd`; `a\bbc` gives
  `abc`; `abc\u00e9de` gives `abc` (runs `abc` and `de`; `abc` is
  longer); a 20-char literal gives the 16-unit
  window around its rarest unit; `[a]bc` gives `abc`; `[ab]cd` gives
  `cd`; nesting deeper than `kMaxStartSetDepth`: none.
- [ ] **Step 2: Dump test** (lit, `%hermes -dump-bytecode -target=HBC
  -Xes6-block-scoping`, FileCheck): `RequiredLiteral:` for re17, a
  literal inside a `+` loop, an alternation with a common literal; no
  such line for `/abc/i`, a lookaround-only literal and `x*`.
- [ ] **Step 3: Run; expected: both fail** (no fields, no dump line).
- [ ] **Step 4: Implement** the analysis per "The analysis" above, the
  header fields and the dump line.
- [ ] **Step 5: Tests pass; `lit.sh cmake-build-asan test/hermes
  test/Regex` (whichever exist) and the regex unit tests pass.**
- [ ] **Step 6: Mutations, each must fail a named test:** loops take
  their body's literal even when `min == 0` (`x*`, `(?:ab)*c`
  cases); alternations take the first alternative's literal (`abc|abd`);
  lookarounds analysed like groups (`(?<=abcd)x`); case-insensitive
  regex keeps a literal: two separate mutations, dropping the per-node
  `icase` check (`/(?i:abc)/` fails) and dropping the global-flag check
  (`/(?-i:abc)/i` fails).
- [ ] **Step 7: Commit.**

### Task 2: The prefilter in the search

**Files:**
- Modify: `lib/Regex/Executor.cpp` (`searchWithBytecodeImpl`
  :1721-1778), `include/hermes/Regex/RegexTypes.h` (a test-only flag
  `matchNoRequiredLiteral = 1 << 5`, documented like
  `matchNoStartFilter` :48-51), `unittests/Support/RegexTest.cpp`.
- Create: `test/hermes/regexp-required-literal.js`,
  `test/hermes/regexp-required-literal-stats.js`.

**Interfaces:**
- Consumes: Task 1's header fields.
- Produces: `HERMES_SLOW_STATISTIC(NumRegexRequiredLiteralRejects, ...)`
  in Executor.cpp, counted once per search the prefilter rejects.

- [ ] **Step 1: Differential unit test** `expectRequiredLiteralTransparent`
  in the form of `expectStartFilterTransparent`
  (RegexTest.cpp:1414-1520): for a list of patterns (re17, each Task 1
  pattern with a literal, plus `ab+c`, `(?:x|y)abc`, `abc$`, `^abc`,
  `(?<=a)bc`, `bc(?=d)`, `[^"]*"abc"`, `(?i:abc)x`, `/(?-i:abc)/iu`,
  `abc\u00e9de`), over the same UTF-16, ASCII and
  raw byte inputs extended with inputs that contain the literal only at
  the very end, only before `start`, and overlapping a failed attempt
  (`aabcabd` style), at every start index, sticky and not: the outcome
  with and without `matchNoRequiredLiteral` is the same, skipping a
  baseline that overflows (as `expectStartFilterTransparent` does). The
  raw byte inputs (units >= 0x80 on the char path) are covered only
  here: JS strings reach the char path only when all-ASCII
  (JSRegExp.cpp:384).
- [ ] **Step 2: `test/hermes/regexp-required-literal.js`** (`%hermes -O`
  and `%shermes -O -exec`, `-Xes6-block-scoping`, FileCheck): results
  checked against expected values written in the test for: re17 on a
  non-matching 2 KB string and on a string where it matches; a literal
  in each position of a pattern (start, middle, end); the literal only
  inside the match; first at the very end of the input; `lastIndex`
  at, before and past the literal (global and sticky regexps); a
  lookbehind reading before `lastIndex`; ASCII subjects (char path) and
  non-ASCII subjects (char16_t path); `/u` with surrogate pairs; `split`, `replace` and
  `matchAll` with such regexps.
- [ ] **Step 3: `test/hermes/regexp-required-literal-stats.js`**
  (`REQUIRES: slow_debug`, `-print-stats`, in the form of
  test/hermes/lazy-function-class-stats.js): N non-matching searches of
  a regex with a literal count N rejects; the same N with a sticky regex
  and with an anchored regex count 0 more; derive N in the test.
- [ ] **Step 4: Run; expected:** the differential test fails to compile
  (no flag); the lit result test passes on today's build; the stats test
  fails (no counter).
- [ ] **Step 5: Implement:** compute `onlyAtStart` before the
  prefilter; when `!onlyAtStart`, `requiredLength > 0` and the flag is
  clear, search `[first + start, first + length)`: for char input,
  `memchr` for `required[requiredRareIndex]` from `start +
  requiredRareIndex` up to the last position where the whole literal
  fits, then compare the full literal at `p - requiredRareIndex`; for
  char16_t input, the same with a unit loop. Not found: count the
  statistic and return `NoMatch`. Found: run the matcher as today (from
  `start`).
- [ ] **Step 6: Tests pass on cmake-build-asan; the lit tests on
  cmake-build-release-hv32 and cmake-build-boxed; `lit.sh
  cmake-build-asan test/hermes` and the regex unit tests pass.**
- [ ] **Step 7: Mutations, each must fail a named test:** search from
  `start + 1` (differential test: literal at `start`); stop one position
  early (the "first at the very end" lit case and the differential
  test); run the prefilter for sticky searches (stats test); compare
  the literal at `p` instead of `p - requiredRareIndex` (differential
  test).
- [ ] **Step 8: Commit.**

### Task 3: Gate and issues (controller)

- [ ] **Step 1: `check-hermes`** on cmake-build-asan,
  cmake-build-release, cmake-build-release-hv32, cmake-build-boxed.
- [ ] **Step 2: Base tree** at the commit before Task 1
  (/tmp/claude-1000/ibexgaps/before, checkout and rebuild `hermes
  hermesc shermes-dep`).
- [ ] **Step 3: Micros**, interpreter, `run.py --rounds 5`:
  `re-scan-nomatch` (group A) improves beyond spread;
  `re-exec-match`, `re-exec-nomatch`, `re-split`, `re-replace-literal`,
  `re-replace-short` within spread or better.
- [ ] **Step 4: Octane RegExp per statement** (regexp-stmt harness,
  README "regexp-stmt"): groups A, D and E before and after.
- [ ] **Step 5: Octane and React** (`gate.py -r 9`) within spread;
  Octane RegExp improves.
- [ ] **Step 6: Record** on dz 01a26bb9-4981; mark roadmap Task 19
  done; commit.
