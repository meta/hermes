/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Speculative parsing in conditional consequents (Flow/TS) and Flow async
// arrow headers must preserve non-fatal parser errors when the speculative
// parse succeeds, keep Pass 1's deeper diagnostic when Pass 2 fails earlier,
// honor -ferror-limit, report recursion-limit errors, avoid exponential
// reparsing on nested invalid consequents, and not reject valid Flow/JS code
// when Pass 1 has false arrow-parameter errors.

// RUN: (! printf '1 ? new x?.b() : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-10 %s
// RUN: (! printf '1 ? new x?.b() : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-10 %s
// RUN: (! printf '1 ? new x?.b() : 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-10 %s
// RUN: (! printf '1 ? (2 ? new x?.b() : 3) : 4;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-15 %s
// RUN: (! printf '1 ? (2 ? new x?.b() : 3) : 4;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-15 %s
// RUN: (! printf '1 ? new new a()?.b() : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-16 %s
// RUN: (! printf '1 ? new new a()?.b() : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-16 %s
// RUN: (! printf '1 ? a?.b`abc` : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=TAG-9 %s
// RUN: (! printf '1 ? a?.b`abc` : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=TAG-9 %s
// RUN: (! printf 'async (x = new a?.b()) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-17 %s
// RUN: (! printf '1 ? <T>(x) => { new super(); } : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=GEN-SUPER %s
// RUN: (! printf '1 ? <T>(x) => { new a?.b(); } : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-22 %s
// RUN: (! printf '1 ? <T>(x) => new a?.b() : 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-20 %s
// RUN: (! printf '1 ? <T>(x): T => new a?.b() : 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-23 %s
// RUN: (! printf '1 ? async (x = new a?.b()): T => 1 : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-21 %s
// RUN: (! printf '1 ? async (x): Foo[] => { new super(); } : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=ASYNC-SUPER-31 %s
// RUN: (! printf '1 ? async <T>(x): {a: U} => new super(1) : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=ASYNC-SUPER-33 %s
// RUN: (! printf 'function g() { return 1 ? new x?.b() : 2; }\n' | %hermes -parse-ts -lazy - 2>&1) | %FileCheck --check-prefix=OPT-32 %s

// Error limit must be enforced during replay.
// RUN: (! printf '1 ? [new x?.b(), new y?.b()] : 0;\n' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=LIMIT-1 %s
// RUN: (! printf '1 ? [new x?.b(), new y?.b(), new z?.b()] : 0;\n' | %hermesc -parse-ts -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=LIMIT-2 %s

// First-token lexer errors after '?' (and after 'async') must be emitted only
// once even when Pass 1 rolls back to Pass 2.
// RUN: (! printf '1 ? 1.a + : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q %s
// RUN: (! printf '1 ? 1.a + : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q %s
// RUN: (! printf '1 ? 1.a + : 2;\n' | %hermesc -parse-flow -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q-LIM %s
// RUN: (! printf '1 ? 1.a + : 2;\n' | %hermesc -parse-ts -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q-LIM %s
// RUN: (! printf '1 ? 1.a : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q-OK %s
// RUN: (! printf '1 ? 1.a : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-Q-OK %s
// RUN: (! printf 'async \001(a);\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-ASYNC %s
// RUN: (! printf 'async \001(a) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=LEX-ASYNC-ARROW %s

// Optional-parameter early returns under CoverTypedParameters::Yes must keep
// diagnostics pending in the collector.
// RUN: (! printf '(a? \001) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-LEX %s
// RUN: (! printf '(a? \001) => 1;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-LEX %s
// RUN: (! printf '(a?: \001T) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-TYPE-LEX %s
// RUN: (! printf '(a?: \001T) => 1;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-TYPE-LEX %s
// RUN: (! printf '(a?: +) => 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-TYPE-ERR %s
// RUN: (! printf '(a?: +) => 1;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-PARAM-TYPE-ERR %s

// Deeply nested conditionals with a non-fatal error must remain linear (not
// exponentially reparse Pass 1/Pass 2 at each level).
// RUN: (! printf 'x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (new a?.b()) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! printf 'x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (x ? (new a?.b()) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2) : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="new a?.b()"; exec("for _ in range(20): s=\"x ? ((a): T => \" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="new a?.b()"; exec("for _ in range(20): s=\"x ? ((a): T => \" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="(a.b): T => 1"; exec("for _ in range(20): s=\"x ? (\" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-PARAM-20 %s
// RUN: (! %python -c 's="(a.b): T => 1"; exec("for _ in range(20): s=\"x ? (\" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-PARAM-20 %s
// RUN: printf 'x ? (q): T[] => (h) : g => y ? (e) : f => p ? (a): T[] => (b.m) : c => 2 : z;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-EXCL-GATE %s
// RUN: printf 'x ? (q): T[] => (h) : g => y ? (e) : f => p ? (a): T[] => (b.m) : c => 2 : z;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-EXCL-GATE %s
// RUN: printf '1 ? (a) : c => (1 ? (a) : c => 1);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-PASS2-AST %s
// RUN: printf '1 ? (a) : c => (1 ? (a) : c => 1);\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-PASS2-AST %s
// RUN: printf '1 ? async (x): T => (x) : c => (1 ? async (x): T => (x) : c => 1);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-ASYNC-AST %s
// RUN: printf 'x ? (a): T[] => (x ? (a): T[] => (b) : c => 2) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-EXCL-AST %s
// RUN: printf 'x ? (a): T[] => (x ? (a): T[] => (b) : c => 2) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CACHE-EXCL-AST %s
// Cached candidate-colon exclusion failures must still fail on re-entry rather
// than bypassing cover-only gating and continuing past the failed construct.
// RUN: (! printf 'w ? (x) : y => { switch (q) { case (a = 1.a): T[] => () : c => 1; case 2: new super(); } };\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CACHE-WINEXCL-FAIL %s
// RUN: (! printf 'w ? (x) : y => { switch (q) { case (a = 1.a): T[] => () : c => 1; case 2: new super(); } };\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CACHE-WINEXCL-FAIL %s
// RUN: (! printf 'w ? (x) : y => { q ? (a = 1.a): T[] => () : c => 1; new super(); };\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CACHE-WINEXCL-FAIL %s
// RUN: (! printf 'w ? (x) : y => { q ? (a = 1.a): T[] => () : c => 1; new super(); };\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CACHE-WINEXCL-FAIL-TS %s
// Cached successful switch suffix exclusion with a cover-only prefix element
// must preserve the AST so Sema reports the prefix error instead of exiting
// silently with no diagnostic.
// RUN: (! printf 'w ? (x) : y => { switch (q) { case (), (a): T[] => (b) : c => 1; } };\n' | %hermesc -parse-flow -dump-ir - 2>&1) | %FileCheck --check-prefix=CACHE-SUFFIX-PREFIX-COVER %s
// RUN: (! printf 'w ? (x) : y => { switch (q) { case (), (a): T[] => (b) : c => 1; } };\n' | %hermesc -parse-ts -dump-ir - 2>&1) | %FileCheck --check-prefix=CACHE-SUFFIX-PREFIX-COVER %s
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"1 ? async(a) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"1 ? (a) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"1 ? (a) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"x ? async(a): T => (a) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"x ? (a): T[] => (\" + s + \") : c => 2\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"x ? (a): T[] => (\" + s + \") : c => 2\""); print(s + ";")' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"c ? async (x): T => async (y): U => (\" + s + \") : z => 2\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"c ? x => async (y): T => (\" + s + \") : z => 2\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="x"; exec("for _ in range(25): s=\"async(\" + s + \")\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's=""; exec("for _ in range(25): s=\"switch(q){case (a): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's=""; exec("for _ in range(25): s=\"switch(q){case (a): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: %python -c 's="1;"; exec("for _ in range(25): s=\"switch(q){case (a): T[] => (b) : c => { \" + s + \" };}\""); print(s)' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1;"; exec("for _ in range(25): s=\"switch(q){case (a): T[] => (b) : c => { \" + s + \" };}\""); print(s)' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: %python -c 's=""; exec("for _ in range(25): s=\"switch(q){case 0,(a): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's=""; exec("for _ in range(25): s=\"switch(q){case 0,(a): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"(()=>{ switch(q){ case (a): T => 1, (\" + s + \"): c => 1; } })\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"(()=>{ switch(q){ case (a): T => 1, (\" + s + \"): c => 1; } })\""); print(s + ";")' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: (! %python -c 's="1 +;"; exec("for _ in range(25): s=\"switch(q){case (a): T[] => 1, (b): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="1 +;"; exec("for _ in range(25): s=\"switch(q){case (a): T[] => 1, (b): c => {\" + s + \"};}\""); print(s)' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"()=>{switch(q){case async (a): T[] => (b): c => (\" + s + \");}}\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"()=>{switch(q){case (a): T[] => 1,(\" + s + \"): c => 1;}}\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"()=>{switch(q){case (a): T[] => 1,(\" + s + \"): c => 1;}}\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="a b"; exec("for _ in range(22): s=\"x ? async (a: T): Promise<void> => { await (\" + s + \") } : null\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-BACKTRACK-TS %s
// RUN: (! %python -c 's="new x?.b()"; exec("for _ in range(25): s=\"x ? (a.b) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="new x?.b()"; exec("for _ in range(25): s=\"x ? (a.b) : c => (\" + s + \")\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="new a?.b()"; exec("for _ in range(25): s=\"(q ? y = z = (\" + s + \") : c => 2)\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="new a?.b()"; exec("for _ in range(25): s=\"(q ? y = z = (\" + s + \") : c => 2)\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-20 %s
// RUN: (! %python -c 's="1"; exec("for _ in range(300): s=\"(1 ? (a.b) : c => (\" + s + \"))\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s
// RUN: (! %python -c 's="1"; exec("for _ in range(300): s=\"(1 ? (a.b) : c => (\" + s + \"))\""); print(s + ";")' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s
// RUN: (! %python -c 's="1"; exec("for _ in range(300): s=\"(function(){ switch(q){ case (\" + s + \"): 1; } })\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"x ? (a): T[] => (\" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"x ? (a): T[] => (\" + s + \") : 2\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 's="@"; exec("for _ in range(25): s=\"(1 ? <T>(x): U => (\" + s + \") : c => 2)\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-GENERIC-ERR %s
// Nested Flow+JSX `<` probes (malformed JSX expression containers and nested
// generic arrows with block bodies) must not reparse exponentially.
// RUN: (! %python -c 's="1 +"; exec("for _ in range(25): s=\"<div>{\" + s + \"}</div>\""); print(s + ";")' | %hermesc -parse-flow -parse-jsx -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-JSX-ERR %s
// RUN: (! printf 'w ? (x) : y => (<div>{1 +}</div>);\n' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=COND-JSX-ERR %s
// RUN: (! %python -c 's="1"; exec("for _ in range(1100): s=\"<div>{\" + s + \"}</div>\""); print(s + ";")' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"<T>(x) => { \" + s + \" }\""); print(s + ";")' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// A discarded JSX probe hitting the recursion limit inside a trailing comment
// must still fall back to Flow generic arrow type parameters.
// RUN: %python -c 'print("const id = <T>(x) => x; /* {" + "("*1100 + "1" + ")"*1100 + "} */")' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// RUN: %python -c 'print("1 ? <T>(x) => (a.b) : c => 2; /* {" + "("*1100 + "1" + ")"*1100 + "} */")' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// Nested generic arrows combined with a recursion-limit-hitting comment (and
// over-deep nested generic arrows) must also stay fast.
// RUN: %python -c 'n=20; print("<T>(x)=>{"*n + "1" + "}"*n + "; /* {" + "("*1100 + "1" + ")"*1100 + "} */")' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// RUN: (! %python -c 's="1"; exec("for _ in range(1100): s=\"f(<T>(x) => { \" + s + \" })\""); print(s + ";")' | %hermesc -parse-flow -parse-jsx -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s
// RUN: printf '<T>(x) => { <U>(y) => { return y; } };\n' | %hermesc -parse-flow -parse-jsx -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-JSX-GEN-AST %s
// Deep plain malformed conditionals (no typed arrows) and nested multi-separator
// conditionals must stay fast without exponential exclusion blowup. The 25-deep
// chain below is valid grammar, but exceeds `kMaxMultiColonExcludeDepth` (2) so
// it is rejected cleanly rather than timing out.
// RUN: (! %python -c 'print("x?"*40 + "1" + ":2"*39 + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=PLAIN-COND-ERR %s
// RUN: (! %python -c 'print("x?"*40 + "1" + ":2"*39 + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=PLAIN-COND-ERR %s
// RUN: (! %python -c 's="(d)"; exec("for _ in range(25): s=\"x ? (a): T[] => y ? (b) : c => \" + s + \" : e => 1\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: %python -c 's="1"; exec("for i in range(24): s = (\"x ? (a): T[] => y ? (b) : c => \" + s + \" : e => 1\") if i%2==0 else (\"x ? (\" + s + \") : c => 1\")"); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// Nested typed async-arrow chains calling async(...), alternating mixed
// conditional shapes around `()`, and wide malformed plain-type comma switch
// cases (failing either inside the comma expression or in a later statement)
// must stay fast without dropping or misplacing deeper syntax errors
// (dz 01a2b6d8-51ab).
// RUN: %python -c 's="1"; exec("for _ in range(25): s=\"(1 ? async (x): T => async (y): U => async(\" + s + \") : c => 2)\""); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 's="()"; exec("for i in range(25): s = (\"x ? (a.b) : c => \" + s) if i%2==0 else (\"x ? async (a): T => \" + s + \" : c => 1\")"); print(s + ";")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: (! %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T => 1"*400 + ", 1 +;}")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T => 1"*400 + ", 1 +;}")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T => 1"*400 + "; 1 +;}")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// RUN: (! %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T => 1"*400 + "; 1 +;}")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-SYNTAX-ERR %s
// Exact diagnostic preservation when suffix exclusion sees cached commas:
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): T => 1, (1): U[] => 1 +; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR1 %s
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): T => 1, (1): U[] => 1 +; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR1 %s
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): T => 1, (1): U[] => 1; foo(; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR2 %s
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): T => 1, (1): U[] => 1; foo(; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR2 %s
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): c => 1, (): U[] => 1 1; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR3 %s
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): c => 1, (): U[] => 1 1; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR3 %s
// Chained cached commas must propagate the leaf failure location, not the
// intermediate comma position:
// RUN: (! printf 'switch (q) { case (a): T[] => 1, (b): T => 1, x ? (a): (1) => (2) : c => d, (1): U[] => 1 +; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-ERR4 %s
// An error-free `commaPoints` retry must not be rejected because a later inner
// conditional recovered from a discarded Pass-1 arrow parameter error:
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): U => (d) : a => q ? (y.z) : z => a }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-CLEAN %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): U => (d) : a => q ? (y.z) : z => a }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-CLEAN %s
// RUN: (! %python -c 's="a.b"; exec("for _ in range(25): s=\"x ? (\" + s + \") : T => 1 : 2\""); print(s + ";")' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-BACKTRACK-FLOW %s
// RUN: (! %python -c 's="a.b"; exec("for _ in range(25): s=\"x ? (\" + s + \") : T => 1 : 2\""); print(s + ";")' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-BACKTRACK-TS %s

// Recursion-limit error inside parseConditionalExpression must not be discarded.
// RUN: (! %python -c 'print("function f(){" + "!"*1020 + "(new.target ? 1 : 2);}")' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=REC-LIMIT %s

// Valid code where Pass 1 misreads the alternate as a return type and emits
// false errors must still fall back to Pass 2 with the right AST (both
// non-async and async forms).
// RUN: printf '(x ? (a.b) : c => 2 : T);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CAST-MEMBER %s
// RUN: printf 'switch(q){case x ? (a.b) : c => 2: foo()}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-MEMBER %s
// RUN: printf 'x ? y ? (a.b) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-MEMBER %s
// RUN: printf '(x ? async(a.b) : c => 2 : T);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CAST-ASYNC %s
// RUN: printf 'switch(q){case x ? async(a.b) : c => 2: foo()}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-ASYNC %s
// RUN: printf 'x ? y ? async(a.b) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ASYNC %s
// RUN: printf 'x ? async(a.b) : (c) => (d): T => 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ALT-TYPED-ASYNC %s
// RUN: printf 'switch(q){case x ? async (a) => (b.c) : d => 2: foo()}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-CONCISE-ASYNC %s
// RUN: printf 'x ? y ? async (a) => (b.c) : d => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONCISE-ASYNC %s
// RUN: printf 'switch(q){case x ? d => (a.b) : c => 2: foo()}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-CONCISE-ARROW %s

// OPT-10: <stdin>:1:10: error: Constructor calls may not contain an optional chain
// OPT-10: Emitted 1 errors. exiting.
// OPT-15: <stdin>:1:15: error: Constructor calls may not contain an optional chain
// OPT-15: Emitted 1 errors. exiting.
// OPT-16: <stdin>:1:16: error: Constructor calls may not contain an optional chain
// OPT-16: Emitted 1 errors. exiting.
// OPT-17: <stdin>:1:17: error: Constructor calls may not contain an optional chain
// OPT-17: Emitted 1 errors. exiting.
// OPT-20: <stdin>:1:20: error: Constructor calls may not contain an optional chain
// OPT-20: Emitted 1 errors. exiting.
// OPT-21: <stdin>:1:21: error: Constructor calls may not contain an optional chain
// OPT-21: Emitted 1 errors. exiting.
// OPT-22: <stdin>:1:22: error: Constructor calls may not contain an optional chain
// OPT-22: Emitted 1 errors. exiting.
// OPT-23: <stdin>:1:23: error: Constructor calls may not contain an optional chain
// OPT-23: Emitted 1 errors. exiting.
// OPT-32: <stdin>:1:32: error: Constructor calls may not contain an optional chain
// OPT-32: Emitted 1 errors. exiting.
// TAG-9: <stdin>:1:9: error: invalid use of tagged template literal in optional chain
// TAG-9: Emitted 1 errors. exiting.
// GEN-SUPER: <stdin>:1:21: error: cannot use 'new' with 'super()'
// GEN-SUPER: Emitted 1 errors. exiting.
// ASYNC-SUPER-31: <stdin>:1:31: error: cannot use 'new' with 'super()'
// ASYNC-SUPER-31: Emitted 1 errors. exiting.
// ASYNC-SUPER-33: <stdin>:1:33: error: cannot use 'new' with 'super()'
// ASYNC-SUPER-33: Emitted 1 errors. exiting.
// LIMIT-1: <stdin>:1:11: error: Constructor calls may not contain an optional chain
// LIMIT-1: error: too many errors emitted
// LIMIT-1-NOT: Constructor calls may not contain an optional chain
// LIMIT-1: Emitted 1 errors. exiting.
// LIMIT-2: <stdin>:1:11: error: Constructor calls may not contain an optional chain
// LIMIT-2: <stdin>:1:23: error: Constructor calls may not contain an optional chain
// LIMIT-2: error: too many errors emitted
// LIMIT-2-NOT: Constructor calls may not contain an optional chain
// LIMIT-2: Emitted 2 errors. exiting.
// LEX-Q: <stdin>:1:5: error: invalid numeric literal
// LEX-Q-NOT: invalid numeric literal
// LEX-Q: <stdin>:1:11: error: invalid expression
// LEX-Q: Emitted 2 errors. exiting.
// LEX-Q-LIM: <stdin>:1:5: error: invalid numeric literal
// LEX-Q-LIM-NOT: invalid numeric literal
// LEX-Q-LIM: <stdin>:1:11: error: invalid expression
// LEX-Q-LIM: error: too many errors emitted
// LEX-Q-LIM: Emitted 2 errors. exiting.
// LEX-Q-OK: <stdin>:1:5: error: invalid numeric literal
// LEX-Q-OK-NOT: invalid numeric literal
// LEX-Q-OK: Emitted 1 errors. exiting.
// LEX-ASYNC: <stdin>:1:7: error: unrecognized Unicode character \u1
// LEX-ASYNC-NOT: unrecognized Unicode character
// LEX-ASYNC: Emitted 1 errors. exiting.
// LEX-ASYNC-ARROW: <stdin>:1:7: error: unrecognized Unicode character \u1
// LEX-ASYNC-ARROW-NOT: unrecognized Unicode character
// LEX-ASYNC-ARROW: Emitted 1 errors. exiting.
// OPT-PARAM-LEX: <stdin>:1:5: error: unrecognized Unicode character \u1
// OPT-PARAM-LEX-NOT: unrecognized Unicode character
// OPT-PARAM-LEX: Emitted 1 errors. exiting.
// OPT-PARAM-TYPE-LEX: <stdin>:1:6: error: unrecognized Unicode character \u1
// OPT-PARAM-TYPE-LEX-NOT: unrecognized Unicode character
// OPT-PARAM-TYPE-LEX: Emitted 1 errors. exiting.
// OPT-PARAM-TYPE-ERR: <stdin>:1:6: error:
// OPT-PARAM-TYPE-ERR: Emitted 1 errors. exiting.
// NESTED-20: error: Constructor calls may not contain an optional chain
// NESTED-20: Emitted 1 errors. exiting.
// NESTED-PARAM-20: error: identifier or pattern expected
// NESTED-PARAM-20: Emitted 1 errors. exiting.
// CACHE-EXCL-GATE: "type": "ConditionalExpression",
// CACHE-EXCL-GATE:   "alternate": {
// CACHE-EXCL-GATE-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-EXCL-GATE:     "name": "g"
// CACHE-EXCL-GATE:     "name": "y"
// CACHE-EXCL-GATE:     "name": "z"
// CACHE-EXCL-GATE:   "consequent": {
// CACHE-EXCL-GATE-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-EXCL-GATE:     "name": "q"
// CACHE-EXCL-GATE:     "body": {
// CACHE-EXCL-GATE-NEXT:       "type": "Identifier",
// CACHE-EXCL-GATE-NEXT:       "name": "h"
// CACHE-PASS2-AST: "type": "ConditionalExpression",
// CACHE-PASS2-AST:   "alternate": {
// CACHE-PASS2-AST-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-PASS2-AST:     "body": {
// CACHE-PASS2-AST-NEXT:       "type": "ConditionalExpression",
// CACHE-PASS2-AST:       "consequent": {
// CACHE-PASS2-AST-NEXT:         "type": "Identifier",
// CACHE-PASS2-AST-NEXT:         "name": "a"
// CACHE-ASYNC-AST: "type": "ConditionalExpression",
// CACHE-ASYNC-AST:   "alternate": {
// CACHE-ASYNC-AST-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-ASYNC-AST:     "body": {
// CACHE-ASYNC-AST-NEXT:       "type": "ConditionalExpression",
// CACHE-ASYNC-AST:       "consequent": {
// CACHE-ASYNC-AST-NEXT:         "type": "ArrowFunctionExpression",
// CACHE-ASYNC-AST:         "async": true
// CACHE-EXCL-AST: "type": "ConditionalExpression",
// CACHE-EXCL-AST:   "alternate": {
// CACHE-EXCL-AST-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-EXCL-AST:   "consequent": {
// CACHE-EXCL-AST-NEXT:     "type": "ArrowFunctionExpression",
// CACHE-EXCL-AST:     "body": {
// CACHE-EXCL-AST-NEXT:       "type": "ConditionalExpression",
// CACHE-EXCL-AST:       "consequent": {
// CACHE-EXCL-AST-NEXT:         "type": "ArrowFunctionExpression",
// CACHE-WINEXCL-FAIL: error: invalid numeric literal
// CACHE-WINEXCL-FAIL-NOT: cannot use 'new' with 'super()'
// CACHE-WINEXCL-FAIL: Emitted 1 errors. exiting.
// CACHE-WINEXCL-FAIL-TS: error: invalid numeric literal
// CACHE-WINEXCL-FAIL-TS: :35: error: invalid expression
// CACHE-WINEXCL-FAIL-TS-NOT: cannot use 'new' with 'super()'
// CACHE-WINEXCL-FAIL-TS: Emitted 2 errors. exiting.
// CACHE-SUFFIX-PREFIX-COVER: error: invalid empty parentheses '( )'
// NESTED-SYNTAX-ERR: error: invalid expression
// NESTED-SYNTAX-ERR: Emitted 1 errors. exiting.
// NESTED-GENERIC-ERR: error: 'identifier' expected in decorator
// NESTED-GENERIC-ERR: Emitted 1 errors. exiting.
// NESTED-JSX-GEN-AST: "type": "ArrowFunctionExpression",
// NESTED-JSX-GEN-AST:   "body": {
// NESTED-JSX-GEN-AST-NEXT:     "type": "BlockStatement",
// NESTED-JSX-GEN-AST:     "type": "ArrowFunctionExpression",
// NESTED-JSX-GEN-AST:       "typeParameters": {
// NESTED-JSX-GEN-AST:         "name": "U"
// NESTED-JSX-GEN-AST:   "typeParameters": {
// NESTED-JSX-GEN-AST:     "name": "T"
// NESTED-JSX-ERR: <stdin>:1:154: error: invalid expression
// NESTED-JSX-ERR: Emitted 1 errors. exiting.
// COND-JSX-ERR: <stdin>:1:26: error: invalid expression
// COND-JSX-ERR: Emitted 1 errors. exiting.
// PLAIN-COND-ERR: error: ':' expected in conditional expression
// CASE-TAIL-ERR1: <stdin>:1:48: error: identifier or pattern expected
// CASE-TAIL-ERR1: <stdin>:1:62: error: invalid expression
// CASE-TAIL-ERR1: Emitted 2 errors. exiting.
// CASE-TAIL-ERR2: <stdin>:1:48: error: identifier or pattern expected
// CASE-TAIL-ERR2: <stdin>:1:66: error: invalid expression
// CASE-TAIL-ERR2: Emitted 2 errors. exiting.
// CASE-TAIL-ERR3: <stdin>:1:60: error: ';' expected
// CASE-TAIL-ERR3: Emitted 1 errors. exiting.
// CASE-TAIL-ERR4: <stdin>:1:78: error: identifier or pattern expected
// CASE-TAIL-ERR4: <stdin>:1:92: error: invalid expression
// CASE-TAIL-ERR4: Emitted 2 errors. exiting.
// CASE-COMMA-CLEAN: "type": "SwitchCase",
// CASE-COMMA-CLEAN:   "test": {
// CASE-COMMA-CLEAN-NEXT:     "type": "SequenceExpression",
// CASE-COMMA-CLEAN:     "type": "ArrowFunctionExpression",
// CASE-COMMA-CLEAN:     "name": "T"
// CASE-COMMA-CLEAN:     "type": "Identifier",
// CASE-COMMA-CLEAN-NEXT:     "name": "b"
// CASE-COMMA-CLEAN:   "consequent": [
// NESTED-BACKTRACK-FLOW: error: ';' expected
// NESTED-BACKTRACK-FLOW: Emitted 1 errors. exiting.
// NESTED-BACKTRACK-TS: error: ')' expected
// NESTED-BACKTRACK-TS: Emitted 1 errors. exiting.
// REC-LIMIT: error: Too many nested expressions/statements/declarations
// REC-LIMIT: Emitted 1 errors. exiting.

// CAST-MEMBER: "type": "TypeCastExpression",
// CAST-MEMBER:   "expression": {
// CAST-MEMBER-NEXT:     "type": "ConditionalExpression",
// CAST-MEMBER:     "alternate": {
// CAST-MEMBER-NEXT:       "type": "ArrowFunctionExpression",
// CAST-MEMBER:     "consequent": {
// CAST-MEMBER-NEXT:       "type": "MemberExpression",

// CASE-MEMBER: "type": "SwitchCase",
// CASE-MEMBER:   "test": {
// CASE-MEMBER-NEXT:     "type": "ConditionalExpression",
// CASE-MEMBER:     "alternate": {
// CASE-MEMBER-NEXT:       "type": "ArrowFunctionExpression",
// CASE-MEMBER:     "consequent": {
// CASE-MEMBER-NEXT:       "type": "MemberExpression",

// NESTED-MEMBER: "type": "ConditionalExpression",
// NESTED-MEMBER:   "alternate": {
// NESTED-MEMBER-NEXT:     "type": "NumericLiteral",
// NESTED-MEMBER:   "consequent": {
// NESTED-MEMBER-NEXT:     "type": "ConditionalExpression",
// NESTED-MEMBER:     "alternate": {
// NESTED-MEMBER-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-MEMBER:     "consequent": {
// NESTED-MEMBER-NEXT:       "type": "MemberExpression",

// CAST-ASYNC: "type": "TypeCastExpression",
// CAST-ASYNC:   "expression": {
// CAST-ASYNC-NEXT:     "type": "ConditionalExpression",
// CAST-ASYNC:     "alternate": {
// CAST-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// CAST-ASYNC:     "consequent": {
// CAST-ASYNC-NEXT:       "type": "CallExpression",

// CASE-ASYNC: "type": "SwitchCase",
// CASE-ASYNC:   "test": {
// CASE-ASYNC-NEXT:     "type": "ConditionalExpression",
// CASE-ASYNC:     "alternate": {
// CASE-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// CASE-ASYNC:     "consequent": {
// CASE-ASYNC-NEXT:       "type": "CallExpression",

// NESTED-ASYNC: "type": "ConditionalExpression",
// NESTED-ASYNC:   "alternate": {
// NESTED-ASYNC-NEXT:     "type": "NumericLiteral",
// NESTED-ASYNC:   "consequent": {
// NESTED-ASYNC-NEXT:     "type": "ConditionalExpression",
// NESTED-ASYNC:     "alternate": {
// NESTED-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-ASYNC:     "consequent": {
// NESTED-ASYNC-NEXT:       "type": "CallExpression",

// ALT-TYPED-ASYNC: "type": "ConditionalExpression",
// ALT-TYPED-ASYNC:   "alternate": {
// ALT-TYPED-ASYNC-NEXT:     "type": "ArrowFunctionExpression",
// ALT-TYPED-ASYNC:   "consequent": {
// ALT-TYPED-ASYNC-NEXT:     "type": "CallExpression",

// CASE-CONCISE-ASYNC: "type": "SwitchCase",
// CASE-CONCISE-ASYNC:   "test": {
// CASE-CONCISE-ASYNC-NEXT:     "type": "ConditionalExpression",
// CASE-CONCISE-ASYNC:     "alternate": {
// CASE-CONCISE-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// CASE-CONCISE-ASYNC:     "consequent": {
// CASE-CONCISE-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// CASE-CONCISE-ASYNC:       "body": {
// CASE-CONCISE-ASYNC-NEXT:         "type": "MemberExpression",

// NESTED-CONCISE-ASYNC: "type": "ConditionalExpression",
// NESTED-CONCISE-ASYNC:   "alternate": {
// NESTED-CONCISE-ASYNC-NEXT:     "type": "NumericLiteral",
// NESTED-CONCISE-ASYNC:   "consequent": {
// NESTED-CONCISE-ASYNC-NEXT:     "type": "ConditionalExpression",
// NESTED-CONCISE-ASYNC:     "alternate": {
// NESTED-CONCISE-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-CONCISE-ASYNC:     "consequent": {
// NESTED-CONCISE-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-CONCISE-ASYNC:       "body": {
// NESTED-CONCISE-ASYNC-NEXT:         "type": "MemberExpression",

// CASE-CONCISE-ARROW: "type": "SwitchCase",
// CASE-CONCISE-ARROW:   "test": {
// CASE-CONCISE-ARROW-NEXT:     "type": "ConditionalExpression",
// CASE-CONCISE-ARROW:     "alternate": {
// CASE-CONCISE-ARROW-NEXT:       "type": "ArrowFunctionExpression",
// CASE-CONCISE-ARROW:     "consequent": {
// CASE-CONCISE-ARROW-NEXT:       "type": "ArrowFunctionExpression",
// CASE-CONCISE-ARROW:       "body": {
// CASE-CONCISE-ARROW-NEXT:         "type": "MemberExpression",
