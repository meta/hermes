/**
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * This source code is licensed under the MIT license found in the
 * LICENSE file in the root directory of this source tree.
 */

// Propagating AllowTypedArrowFunction through assignment RHS, yield arguments,
// nested conditional alternates/consequents, and switch `case` expressions
// prevents return-typed arrow probes from consuming an enclosing `:` in valid
// JS, while preserving parameters across concise-body retries and restoring
// newline flags across SavePoint rollback.

// Assignment RHS (Flow and TS):
// RUN: printf '1 ? x = (a) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASSIGN-ID %s
// RUN: printf '1 ? x = (a) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=ASSIGN-ID %s
// RUN: printf '1 ? x = async(a) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASSIGN-ASYNC %s
// RUN: printf '1 ? x = async(a) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=ASSIGN-ASYNC %s
// RUN: printf '(x ? z = (a.b) : c => 2 : T);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CAST-ASSIGN %s

// Yield / yield* arguments (Flow and TS):
// RUN: printf 'function* g(){return x ? yield (a) : c => 2;}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=YIELD-COND %s
// RUN: printf 'function* g(){return x ? yield (a) : c => 2;}\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=YIELD-COND %s
// RUN: printf 'function* g(){return x ? yield* (a) : c => 2;}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=YIELD-COND %s
// RUN: printf 'function* g(){switch(q){case yield (a): c => 2;}}\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=YIELD-CASE %s
// RUN: printf 'function* g(){switch(q){case yield (a): c => 2;}}\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=YIELD-CASE %s

// Parameters with a type and a default value (Flow):
// RUN: printf 'v = a ? (x: T = 1): U => (y) : z => 1;\n' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck --check-prefix=TYPED-DEFAULT %s
// RUN: printf 'switch (q) { case (x: T = 1): U => (y): z => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty=0 - | %FileCheck --check-prefix=CASE-TYPED-DEFAULT %s

// Nested conditional alternates and consequents (Flow and TS):
// RUN: printf 'x ? x ? a : (b.c) : c => a;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ALT-MEM %s
// RUN: printf 'x ? x ? a : (b.c) : c => a;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ALT-MEM %s
// RUN: printf 'flag ? a ? foo : async(x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ALT-ASYNC %s
// RUN: printf 'flag ? a ? foo : async(x) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ALT-ASYNC %s
// RUN: printf 'x ? y ? (a) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'x ? y ? (a) : c => 2 : 3;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'x ? y ? z ? (a) : c => 2 : 3 : 4;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=TRIPLE-COND-ID %s
// RUN: printf 'x ? y ? z ? (a) : c => 2 : 3 : 4;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=TRIPLE-COND-ID %s
// RUN: printf 'switch (q) { case x ? y ? (a) : c => 2 : 3 : foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-NESTED-COND %s
// RUN: printf 'switch (q) { case x ? y ? (a) : c => 2 : 3 : foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-NESTED-COND %s
// RUN: printf 'x ? y ? (a) : c => 2 : 3, foo();\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'x ? y ? (a) : c => 2 : 3, foo();\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'f(1 ? async (x): Foo[] => (a) : y => 2, z);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'f(c ? async (x): T => (a) : y => 2, z);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf '({cb: c ? async (x): T => (x) : y => 2, z: 1});\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'const p = c ? async (x): T => (x) : y => 2, q = 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'f(x ? y ? (a) : c => 2 : 3, z);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'f(x ? y ? (a) : c => 2 : 3, z);\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ID %s
// RUN: printf 'c ? (a) : x => async (y: T): R => y;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ALT %s
// RUN: printf 'c ? (a) : x => (y: T): R => { return y };\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ALT %s
// RUN: printf 'c ? (a) : x => (y: T): R => { return y };\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ALT %s
// RUN: printf 'x ? (a): T[] => (b) : c => 2, foo();\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=TYPED-ARROW-COND %s
// RUN: printf 'x ? (a): T[] => (b) : c => 2, foo();\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=TYPED-ARROW-COND %s
// RUN: printf 'c ? (a) : x => (y: number): number => x + y;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ALT %s
// RUN: printf 'c ? (a) : x => (y: number): number => x + y;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ALT %s
// RUN: printf 'c ? x => (a) : x => (y: T): R => y;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ARROW-ALT %s
// RUN: printf 'c ? x => (a) : x => (y: T): R => y;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CURRIED-ARROW-ALT %s
// RUN: printf 'x ? <T>(x) => (a) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=GENERIC-ARROW-COND %s
// RUN: printf 'x ? <T>(x) => (a) : c => 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast -pretty-json - | %FileCheck --check-prefix=GENERIC-ARROW-COND %s
// RUN: printf '1 ? async(x): T[] => <T>(a) => (b) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'x ? y ? async(a) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ASYNC %s
// RUN: printf 'x ? y ? async(a) : c => 2 : 3;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-CONS-ASYNC %s
// RUN: printf 'x ? y ? (a): T[] => 1 : (b) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-TYPED-INNER %s
// RUN: printf 'x ? y ? (a): T[] => 1 : (b) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-TYPED-INNER %s
// RUN: printf 'switch (q) { case (a): c => 2, foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-BODY-COMMA %s
// RUN: printf 'switch (q) { case (a): c => 2, foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-BODY-COMMA %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): c => 2, foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): c => 2, foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case (a): T[] => (b): c => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): T[] => (b): c => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'x ? (a): T[] => (b): U[] => (c) : d => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CHAIN-ARROW %s
// RUN: printf 'x ? (a): T[] => (b): U[] => (c) : d => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CHAIN-ARROW %s
// RUN: printf 'x ? (a): T[] => (b) : c => (d): U[] => d;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CHAIN-ARROW-ALT %s
// RUN: printf 'switch (q) { case (a): T[] => (b) : c => (d): U[] => d; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): T[] => (b) : c => (d): U[] => d; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'x ? (x): T[] => y ? (a) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ARROW-INNER-COND %s
// RUN: printf 'x ? (a): T[] => (b): c => (x ? (a): T[] => (b): c => 1);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-EXCL-COND %s
// RUN: printf 'x ? (a): T[] => (b): c => (x ? (a): T[] => (b): c => 1);\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-EXCL-COND %s
// RUN: printf 'switch (q) { case (a): T[] => (b): c => { switch (q) { case (a): T[] => (b): c => 1; } }; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): T[] => (b): c => { switch (q) { case (a): T[] => (b): c => 1; } }; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case 0, (a): T[] => (b) : c => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case 0, (a): T[] => (b) : c => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): U[] => (d) : c => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TWO-TYPED %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): U[] => (d) : c => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TWO-TYPED %s
// RUN: printf 'switch (q) { case x ? (a): T[] => (b) : c => 2, (d): U[] => (e) : f => 1; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case x ? (a): T[] => (b) : c => 2, (d): U[] => (e) : f => 1; }\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (a): T => (b.c) : d => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): T => (b.c) : d => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'x ? (a): T[] => async (b) : c => await;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (a): T[] => async (b) : c => await.x;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (a): T[] => async (b) : c => await; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (): T => (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (): T => (b) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'x ? (...a): T => (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (...a): T => (b) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'x ? (a,): T => (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (a,): T => (b) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (): T => (b) : c => 1; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (): T => (b) : c => 1; }\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'x ? (a): T[] => y ? ()=>{switch(q){case (a): T[] => (b) : c => 1;}} : (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (a): T[] => y ? ()=>{switch(q){case (a): T[] => (b) : c => 1;}} : (b) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'var x=1,y=1,q=1,b=2; var f = x ? (a): T[] => y ? ()=>{switch(q){case (a): T[] => (b) : c => 1;}} : (b) : c => 1; print(typeof f);\n' | %hermes -parse-flow -lazy - | %FileCheck --check-prefix=TYPEOF-FN %s
// RUN: (! printf 'x ? (a): T[] => (b.c) : c => { new super(); };\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=DEEP-EXCL-SUPER %s
// RUN: (! printf 'x ? (a): T[] => (b.c) : c => { new super(); };\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=DEEP-EXCL-SUPER %s
// RUN: (! printf 'switch (q) { case (a): T[] => (b.c) : d => { new super(); } }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=DEEP-EXCL-SUPER %s
// RUN: (! printf 'switch (q) { case (a): T[] => (b.c) : d => { new super(); } }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=DEEP-EXCL-SUPER %s
// RUN: %python -c 'print("switch(q){case " + "0,"*4000 + "1:break;}")' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: %python -c 'print("switch(q){case " + "0,"*4000 + "1:break;}")' | %hermesc -parse-ts -dump-ast - >/dev/null
// RUN: printf 'x ? async(p) ? a : (b): T => 1 : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-CALL-COND %s
// RUN: printf 'x ? async(p) ? (a): T => 1 : 2 : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-CALL-COND %s
// RUN: printf 'x ? async(y) ? (b.c) : d => (e) : f => {} : (g) => h;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-CALL-COND %s
// RUN: printf 'switch (q) { case 0, (a): c => foo(bar); }\n' | %hermesc -parse-flow -dump-ast -dump-source-location=range -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-RANGE %s
// RUN: printf 'switch (q) { case 0, (a): c => foo(bar); }\n' | %hermesc -parse-ts -dump-ast -dump-source-location=range -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-RANGE %s
// RUN: printf 'x ? (a): T[] => y ? z : (b.c) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? (a): T[] => y ? z : (b.c) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (a): T[] => y ? z : (b.c) : c => 1; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case (a): T[] => y ? z : (b.c) : c => 1; }\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'x ? (a): T[] => y ? z : async(b) : c => await;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? z = (): T => (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? z = (): T => (b) : c => 1;\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case z = (): T => (b) : c => 1; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'switch (q) { case z = (): T => (b) : c => 1; }\n' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: printf 'x ? a => (): T => (b) : c => 1;\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'function* g() { x ? yield (): T => (b) : c => 1; }\n' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: printf 'x ? async(a) : c => (b): U[] => 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CALL-ASYNC-ALT %s
// RUN: (! printf 'x ? (a): T => (b.c) : c => new x?.b();\n' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-CHAIN-ONLY %s
// RUN: (! printf 'x ? (a): T => (b.c) : c => new x?.b();\n' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-CHAIN-ONLY %s
// RUN: (! printf 'switch (q) { case (a): T => (b.c) : c => new x?.b(); }\n' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-CHAIN-ONLY %s
// RUN: (! printf 'switch (q) { case (a): T => (b.c) : c => new x?.b(); }\n' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=OPT-CHAIN-ONLY %s
// RUN: %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T[] => 1"*400 + ";}")' | %hermesc -parse-flow -dump-ir - >/dev/null
// RUN: %python -c 'print("switch(q){case (a): T[] => (b): c => 1" + ", (z): T[] => 1"*400 + ";}")' | %hermesc -parse-ts -dump-ir - >/dev/null
// RUN: (! printf 'switch (q) { case 1.a, (a): T[] => (b.c) : d => { new super(); } }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-ERR %s
// RUN: (! printf 'switch (q) { case 1.a, (a): T[] => (b.c) : d => { new super(); } }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-ERR %s
// RUN: (! printf 'w ? () => { switch (q) { case 1.a, (a): T[] => (b.c) : d => { new super(); } } } : 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-ERR %s
// RUN: (! printf 'w ? () => { switch (q) { case 1.a, (a): T[] => (b.c) : d => { new super(); } } } : 1;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-ERR %s
// RUN: (! printf 'switch (q) { case 1.a, (a): T[] => (b) : c => new x?.b(); }\n' | %hermesc -parse-flow -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-FIRST %s
// RUN: (! printf 'switch (q) { case 1.a, (a): T[] => (b) : c => new x?.b(); }\n' | %hermesc -parse-ts -ferror-limit=1 -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-EXCL-PREFIX-FIRST %s
// RUN: (! printf 'x ? (a): T => () : 1;\n' | %hermesc -parse-flow -dump-ir - 2>&1) | %FileCheck --check-prefix=EMPTY-ARROW-BODY %s
// RUN: (! printf 'x ? (a): T => () : 1;\n' | %hermesc -parse-ts -dump-ir - 2>&1) | %FileCheck --check-prefix=EMPTY-ARROW-BODY %s
// RUN: (! printf 'x ? (a): T[] => (b,) : 1;\n' | %hermesc -parse-flow -dump-ir - 2>&1) | %FileCheck --check-prefix=TRAILING-COMMA-BODY %s
// RUN: (! printf 'x ? (a): T[] => (b,) : 1;\n' | %hermesc -parse-ts -dump-ir - 2>&1) | %FileCheck --check-prefix=TRAILING-COMMA-BODY %s
// RUN: printf 'x ? y ? z ? (a): T[] => 1 : (b) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=TRIPLE-TYPED-COND %s
// RUN: printf 'x ? y ? z ? (a): T[] => 1 : (b) : c => 2 : 3;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=TRIPLE-TYPED-COND %s
// Multi-separator nested conditionals and switch cases (dz 01a2b69a-741b):
// RUN: printf 'x ? (a): T[] => y ? (b) : c => (d) : e => 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=MULTI-SEP-COND %s
// RUN: printf 'x ? y ? (b): T[] => (c) : d => (e) : f => 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=MULTI-SEP-NESTED %s
// RUN: printf 'x ? y ? (b): T[] => (c) : d => (e) : f => 1;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=MULTI-SEP-NESTED %s
// RUN: printf 'switch (q) { case (a): T[] => y ? (b) : c => (d) : e => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=MULTI-SEP-CASE %s
// RUN: printf 'switch (q) { case (a): T[] => y ? (b) : c => (d) : e => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=MULTI-SEP-CASE %s
// RUN: printf 'x ? y ? (a): T => (b) : c => 1 : 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-NESTED %s
// RUN: printf 'x ? y ? (a): T => (b) : c => 1 : 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-NESTED %s
// RUN: printf 'x ? y ? (a): T => (b.m) : c => 1 : 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-MEM %s
// RUN: printf 'x ? y ? (a): T => (b.m) : c => 1 : 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-MEM %s
// RUN: printf 'switch (q) { case x ? y ? (a): T => (b) : c => 1 : 2: foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-CASE %s
// RUN: printf 'switch (q) { case x ? y ? (a): T => (b) : c => 1 : 2: foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-CASE %s
// RUN: printf '(f(x ? y ? (a): T => (b) : c => 1 : 2) : T);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=SIMPLE-T-IN-CAST %s
// Must preserve existing valid parses and ASTs for ambiguous forms:
// RUN: printf 'const f = x ? (a): U[] => y ? (b): U => (b) : c => c : null;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-NULL-ALT %s
// RUN: printf 'const f = x ? (): U => y ? (b): U => (b) : c => c : null;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-NULL-ALT %s
// RUN: printf 'const f = x ? (): U => y ? (b): U => (b) : c => c : null;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-NULL-ALT %s
// RUN: printf 'switch (q) { case x ? (a): U => async(a) : b => b: break; }\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf 'switch (q) { case x ? async (a): U => (a) : b => b: break; }\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf 'switch (q) { case x ? (a): U => (a) : b => b: foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-CASE-AST %s
// RUN: printf 'switch (q) { case x ? (a): U => (a) : b => b: foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-CASE-AST %s
// RUN: printf '(p, x ? y ? (b): T[] => (c) : d => (e) : f => 1 : T);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=PRESERVE-SEQ-AST %s
// A recovered Pass-1 parameter failure inside a later inner conditional (`y.z`)
// must not make an error-free Pass 2 provisional for an enclosing `case`:
// RUN: printf 'switch (q) { case (b): U => (d) : a => q ? (y.z) : z => a }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-PASS2-CLEAN %s
// RUN: printf 'switch (q) { case (b): U => (d) : a => q ? (y.z) : z => a }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-PASS2-CLEAN %s
// Flow cast-paren context must not leak into nested non-cast delimiters (even
// when the alternate could parse as a Flow type such as a string literal or
// identifier), and direct `(E)` with non-type alternate `f()` must still parse:
// RUN: printf '(<A b={x ? y ? (a): T => (b) : c => 1 : "s"}/>);\n' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// RUN: printf '(<A>{x ? y ? (a): T => (b) : c => 1 : "s"}</A>);\n' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// RUN: printf '(<A {...x ? y ? (a): T => (b) : c => 1 : "s"}/>);\n' | %hermesc -parse-flow -parse-jsx -dump-ast - >/dev/null
// RUN: printf '(function (a = x ? y ? (a): T => (b) : c => 1 : v) {});\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf '(import(x ? y ? (a): T => (b) : c => 1 : "pkg"));\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf '(import(a, x ? y ? (a): T => (b) : c => 1 : v));\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf '(class { p = x ? y ? (a): T => (b) : c => 1 : v; });\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf '(@(x ? y ? (a): T => (b) : c => 1 : v) class {});\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// RUN: printf '(x ? y ? (a): T => (b) : c => 1 : f());\n' | %hermesc -parse-flow -dump-ast - >/dev/null
// Reserved-colon bookkeeping failures must not win bestFailLoc and report
// "':' expected" pointing at an existing ':'.
// RUN: (! printf 'y ? async ([y]): T[] => q ? a.b : async(a) , : 1;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NO-BOGUS-COLON %s
// RUN: printf 'c ? async (x): T => async (y): U => (z) : z => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'c ? async (x) => async (y): T => (a) : z => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ASYNC-CONSEQ %s
// RUN: printf 'c ? x => async (y): T => (z) : z => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=NESTED-ASYNC-CONSEQ %s
// RUN: printf 'f(c ? async (x): T => (z = x ? 1 : 2) : y => 2);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'function async(a){print("CALL"); return 123;} var x=5; var f=1 ? async(x): T => (x) : y => (1 ? 2 : 2); print(typeof f);\n' | %hermes -parse-flow - | %FileCheck --check-prefix=TYPEOF-FN %s
// RUN: printf 'function async(a){print("CALL"); return 123;} var x=5; var f=1 ? async(x): T => (x) : y => (1 ? 2 : 2); print(typeof f);\n' | %hermes -parse-flow -lazy - | %FileCheck --check-prefix=TYPEOF-FN %s
// RUN: printf '1 ? async(x): T => (x) : y => async(z): R => z;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s

// Switch `case` tests with conditional/typed-arrow/comma ambiguity (Flow & TS):
// RUN: printf 'switch (q) { case x ? (a) : c => 2: foo() }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COND-ID %s
// RUN: printf 'switch (q) { case x ? (a) : c => 2: foo() }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COND-ID %s
// RUN: printf 'switch (q) { case x ? async(a) : c => 2: foo() }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COND-ASYNC %s
// RUN: printf 'switch (q) { case x ? async(a) : c => 2: foo() }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COND-ASYNC %s
// RUN: printf 'switch (q) { case (a): T => 1; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-BODY-ARROW %s
// RUN: printf 'switch (q) { case (a): T => 1; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-BODY-ARROW %s
// RUN: printf 'switch (q) { case (a): number => 1: foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): number => 1: foo(); }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-TYPED-ARROW %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): c => 2; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case (a): T[] => 1, (b): c => 2; }\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-TYPED %s
// RUN: printf 'switch (q) { case async (x): T[] => <T>(a): U => 1, b: break; }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-ASYNC %s
// RUN: printf 'switch (q) { case async (x: T): T => (y): U => 1, foo: foo(); }\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CASE-COMMA-ASYNC %s

// Concise-body retry preserves ALL parameter shapes (0, 1 typed, 2, destructured,
// default, rest), works for non-async & TS arrows too, handles inner conditional
// consequent, restores newline flag across SavePoint, and rejects invalid params:
// RUN: printf '1 ? async (x, y): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-TWO-PARAMS %s
// RUN: printf '1 ? async (): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf '1 ? async (x: T): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-ONE-TYPED %s
// RUN: printf '1 ? async ({id}: Props): Promise<void> => (await g(id)) : id => h(id);\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-OBJ-PARAM %s
// RUN: printf '1 ? async ([a, b]): Foo[] => (a) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-ARR-PARAM %s
// RUN: printf '1 ? async (x = 1): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-DEF-PARAM %s
// RUN: printf '1 ? async (...x): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-REST-PARAM %s
// RUN: printf '1 ? async (x): Foo[] => (a.b) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-RET-MEM %s
// RUN: printf '1 ? async(x): T[] => y ? (a) : c => 2 : 3;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-INNER-COND %s
// RUN: printf '1 ? (x, y): Foo[] => (x) : c => 2;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=SYNC-TWO-PARAMS %s
// RUN: printf '1 ? (x, y): Foo[] => (x) : c => 2;\n' | %hermesc -parse-ts -dump-ast -pretty-json - | %FileCheck --check-prefix=SYNC-TWO-PARAMS %s
// RUN: printf '1 ? async (x): Foo[] => (x) : c => 2\n;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=ASYNC-COMMA-ARG %s
// RUN: printf 'x ? async(a.b) : y =>\n 1;\n' | %hermesc -parse-flow -dump-ast -pretty-json - | %FileCheck --check-prefix=CALL-ASYNC-ALT %s
// RUN: printf 'var f = 1 ? async (x, y): Foo[] => (x) : c => 2; print(f.length);\n' | %hermes -parse-flow - | %FileCheck --check-prefix=LEN-2 %s
// RUN: printf 'var f = 1 ? async (x, y): Foo[] => (x) : c => 2; print(f.length);\n' | %hermes -parse-flow -lazy - | %FileCheck --check-prefix=LEN-2 %s
// RUN: (! printf '1 ? async(a.b, y): T[] => 1 : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=BAD-ASYNC-PARAM %s

// JSX probe must not leak AllowTypedArrowFunction::No into trailing conditionals:
// RUN: printf '<div/> ? (a): T => 1 : 2;\n' | %hermesc -parse-flow -parse-jsx -dump-ast -pretty-json - | %FileCheck --check-prefix=JSX-COND-ARROW %s
// RUN: printf '<div/> ? 1 : (a): T => 1;\n' | %hermesc -parse-flow -parse-jsx -dump-ast -pretty-json - | %FileCheck --check-prefix=JSX-ALT-ARROW %s
// RUN: printf 'y = <div/> || 1 ? 1 : (a): T => 1;\n' | %hermesc -parse-flow -parse-jsx -dump-ast -pretty-json - | %FileCheck --check-prefix=JSX-ALT-ARROW %s

// Case expression error diagnostics (no duplicate first-token lexer error;
// deeper Pass 1 error kept across test and statement-list validation):
// RUN: (! printf 'switch (q) { case 1.a + : break; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-LEX %s
// RUN: (! printf 'switch (q) { case <T>(x) => { new super(); }: break; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-SUPER %s
// RUN: (! printf 'switch (q) { case (a): T[] => { new super(); }: break; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TYPED-SUPER %s
// RUN: (! printf 'switch (q) { case (a): T[] => { new super(); }: break; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TYPED-SUPER %s
// RUN: (! printf 'switch (q) { case (x = 1.a): T[] => { new super(); }: break; }\n' | %hermesc -parse-flow -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-NO-DUP-ERR %s
// RUN: (! printf 'switch (q) { case (x = 1.a): T[] => { new super(); }: break; }\n' | %hermesc -parse-ts -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-NO-DUP-ERR %s
// RUN: (! printf 'switch (q) { case 1.a, (a.b): c => 2; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-PREFIX-LEX %s
// RUN: (! printf 'switch (q) { case 1.a, (a.b): c => 2; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-PREFIX-LEX %s
// RUN: (! printf 'switch (q) { case new x?.b(), (a.b): c => 2; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-PREFIX-OPT %s
// RUN: (! printf 'switch (q) { case new x?.b(), (a.b): c => 2; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-PREFIX-OPT %s
// RUN: (! printf 'switch (q) { case f?.<[+T]>(1), (a.b): c => 2; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-PREFIX-VAR %s
// RUN: (! printf 'switch (q) { case 0, (a): c => 1.a; }\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-NO-DUP %s
// RUN: (! printf 'switch (q) { case 0, (a): c => 1.a; }\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=CASE-TAIL-NO-DUP %s
// RUN: (! printf '1 ? (a): T[] => \001(b) : c => new x?.b();\n' | %hermesc -parse-flow -ferror-limit=2 -dump-ast - 2>&1) | %FileCheck --check-prefix=ARROW-NO-DUP-LEX %s
// RUN: (! printf 'x ? (a): T[] => (b): U[] => { new super(); } : 2;\n' | %hermesc -parse-flow -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-ARROW-SUPER %s
// RUN: (! printf 'x ? (a): T[] => (b): U[] => { new super(); } : 2;\n' | %hermesc -parse-ts -dump-ast - 2>&1) | %FileCheck --check-prefix=NESTED-ARROW-SUPER %s

// ASSIGN-ID: "type": "ConditionalExpression",
// ASSIGN-ID:   "alternate": {
// ASSIGN-ID-NEXT:     "type": "ArrowFunctionExpression",
// ASSIGN-ID:   "consequent": {
// ASSIGN-ID-NEXT:     "type": "AssignmentExpression",
// ASSIGN-ID:     "right": {
// ASSIGN-ID-NEXT:       "type": "Identifier",

// ASSIGN-ASYNC: "type": "ConditionalExpression",
// ASSIGN-ASYNC:   "alternate": {
// ASSIGN-ASYNC-NEXT:     "type": "ArrowFunctionExpression",
// ASSIGN-ASYNC:   "consequent": {
// ASSIGN-ASYNC-NEXT:     "type": "AssignmentExpression",
// ASSIGN-ASYNC:     "right": {
// ASSIGN-ASYNC-NEXT:       "type": "CallExpression",

// CAST-ASSIGN: "type": "TypeCastExpression",
// CAST-ASSIGN:   "expression": {
// CAST-ASSIGN-NEXT:     "type": "ConditionalExpression",
// CAST-ASSIGN:     "alternate": {
// CAST-ASSIGN-NEXT:       "type": "ArrowFunctionExpression",
// CAST-ASSIGN:     "consequent": {
// CAST-ASSIGN-NEXT:       "type": "AssignmentExpression",
// CAST-ASSIGN:       "right": {
// CAST-ASSIGN-NEXT:         "type": "MemberExpression",

// YIELD-COND: "type": "ConditionalExpression",
// YIELD-COND:   "alternate": {
// YIELD-COND-NEXT:     "type": "ArrowFunctionExpression",
// YIELD-COND:   "consequent": {
// YIELD-COND-NEXT:     "type": "YieldExpression",

// YIELD-CASE: "type": "SwitchCase",
// YIELD-CASE:   "test": {
// YIELD-CASE-NEXT:     "type": "YieldExpression",
// YIELD-CASE:   "consequent": [
// YIELD-CASE:     "type": "ArrowFunctionExpression",

// NESTED-ALT-MEM: "type": "ConditionalExpression",
// NESTED-ALT-MEM:   "alternate": {
// NESTED-ALT-MEM-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-ALT-MEM:   "consequent": {
// NESTED-ALT-MEM-NEXT:     "type": "ConditionalExpression",
// NESTED-ALT-MEM:     "alternate": {
// NESTED-ALT-MEM-NEXT:       "type": "MemberExpression",

// NESTED-ALT-ASYNC: "type": "ConditionalExpression",
// NESTED-ALT-ASYNC:   "alternate": {
// NESTED-ALT-ASYNC-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-ALT-ASYNC:   "consequent": {
// NESTED-ALT-ASYNC-NEXT:     "type": "ConditionalExpression",
// NESTED-ALT-ASYNC:     "alternate": {
// NESTED-ALT-ASYNC-NEXT:       "type": "CallExpression",

// NESTED-CONS-ID: "type": "ConditionalExpression",
// NESTED-CONS-ID:   "alternate": {
// NESTED-CONS-ID-NEXT:     "type": "NumericLiteral",
// NESTED-CONS-ID:   "consequent": {
// NESTED-CONS-ID-NEXT:     "type": "ConditionalExpression",
// NESTED-CONS-ID:     "alternate": {
// NESTED-CONS-ID-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-CONS-ID:     "consequent": {
// NESTED-CONS-ID-NEXT:       "type": "Identifier",

// NESTED-CONS-ASYNC: "type": "ConditionalExpression",
// NESTED-CONS-ASYNC:   "alternate": {
// NESTED-CONS-ASYNC-NEXT:     "type": "NumericLiteral",
// NESTED-CONS-ASYNC:   "consequent": {
// NESTED-CONS-ASYNC-NEXT:     "type": "ConditionalExpression",
// NESTED-CONS-ASYNC:     "alternate": {
// NESTED-CONS-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-CONS-ASYNC:     "consequent": {
// NESTED-CONS-ASYNC-NEXT:       "type": "CallExpression",

// NESTED-TYPED-INNER: "type": "ConditionalExpression",
// NESTED-TYPED-INNER:   "alternate": {
// NESTED-TYPED-INNER-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-TYPED-INNER:   "consequent": {
// NESTED-TYPED-INNER-NEXT:     "type": "ConditionalExpression",
// NESTED-TYPED-INNER:     "alternate": {
// NESTED-TYPED-INNER-NEXT:       "type": "Identifier",
// NESTED-TYPED-INNER:     "consequent": {
// NESTED-TYPED-INNER-NEXT:       "type": "ArrowFunctionExpression",

// CASE-COND-ID: "type": "SwitchCase",
// CASE-COND-ID:   "test": {
// CASE-COND-ID-NEXT:     "type": "ConditionalExpression",
// CASE-COND-ID:     "alternate": {
// CASE-COND-ID-NEXT:       "type": "ArrowFunctionExpression",
// CASE-COND-ID:     "consequent": {
// CASE-COND-ID-NEXT:       "type": "Identifier",

// CASE-COND-ASYNC: "type": "SwitchCase",
// CASE-COND-ASYNC:   "test": {
// CASE-COND-ASYNC-NEXT:     "type": "ConditionalExpression",
// CASE-COND-ASYNC:     "alternate": {
// CASE-COND-ASYNC-NEXT:       "type": "ArrowFunctionExpression",
// CASE-COND-ASYNC:     "consequent": {
// CASE-COND-ASYNC-NEXT:       "type": "CallExpression",

// CASE-BODY-ARROW: "type": "SwitchCase",
// CASE-BODY-ARROW:   "test": {
// CASE-BODY-ARROW-NEXT:     "type": "Identifier",
// CASE-BODY-ARROW:   "consequent": [
// CASE-BODY-ARROW:     "type": "ArrowFunctionExpression",

// CASE-TYPED-ARROW: "type": "SwitchCase",
// CASE-TYPED-ARROW:   "test": {
// CASE-TYPED-ARROW-NEXT:     "type": "ArrowFunctionExpression",
// CASE-TYPED-ARROW:     "returnType": {
// CASE-TYPED-ARROW-NEXT:       "type": "{{(TS)?}}TypeAnnotation",

// CASE-COMMA-TYPED: "type": "SwitchCase",
// CASE-COMMA-TYPED:   "test": {
// CASE-COMMA-TYPED-NEXT:     "type": "SequenceExpression",
// CASE-COMMA-TYPED:     "expressions": [
// CASE-COMMA-TYPED:       "type": "ArrowFunctionExpression",
// CASE-COMMA-TYPED:       "type": "Identifier",
// CASE-COMMA-TYPED:   "consequent": [
// CASE-COMMA-TYPED:     "type": "ArrowFunctionExpression",

// CASE-COMMA-ASYNC: "type": "SwitchCase",
// CASE-COMMA-ASYNC:   "test": {
// CASE-COMMA-ASYNC-NEXT:     "type": "SequenceExpression",
// CASE-COMMA-ASYNC:     "expressions": [
// CASE-COMMA-ASYNC:       "type": "ArrowFunctionExpression",
// CASE-COMMA-ASYNC:       "async": true
// CASE-COMMA-ASYNC:       "type": "Identifier",

// ASYNC-TWO-PARAMS: "type": "ConditionalExpression",
// ASYNC-TWO-PARAMS:   "consequent": {
// ASYNC-TWO-PARAMS-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-TWO-PARAMS:     "params": [
// ASYNC-TWO-PARAMS:       "name": "x"
// ASYNC-TWO-PARAMS:       "name": "y"
// ASYNC-TWO-PARAMS:     "async": true

// ASYNC-ONE-TYPED: "type": "ConditionalExpression",
// ASYNC-ONE-TYPED:   "consequent": {
// ASYNC-ONE-TYPED-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-ONE-TYPED:     "params": [
// ASYNC-ONE-TYPED:       "name": "x",
// ASYNC-ONE-TYPED:       "typeAnnotation": {
// ASYNC-ONE-TYPED:     "async": true

// ASYNC-OBJ-PARAM: "type": "ConditionalExpression",
// ASYNC-OBJ-PARAM:   "consequent": {
// ASYNC-OBJ-PARAM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-OBJ-PARAM:     "params": [
// ASYNC-OBJ-PARAM:       "type": "ObjectPattern",

// ASYNC-ARR-PARAM: "type": "ConditionalExpression",
// ASYNC-ARR-PARAM:   "consequent": {
// ASYNC-ARR-PARAM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-ARR-PARAM:     "params": [
// ASYNC-ARR-PARAM:       "type": "ArrayPattern",

// ASYNC-DEF-PARAM: "type": "ConditionalExpression",
// ASYNC-DEF-PARAM:   "consequent": {
// ASYNC-DEF-PARAM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-DEF-PARAM:     "params": [
// ASYNC-DEF-PARAM:       "type": "AssignmentPattern",

// ASYNC-REST-PARAM: "type": "ConditionalExpression",
// ASYNC-REST-PARAM:   "consequent": {
// ASYNC-REST-PARAM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-REST-PARAM:     "params": [
// ASYNC-REST-PARAM:       "type": "RestElement",

// ASYNC-RET-MEM: "type": "ConditionalExpression",
// ASYNC-RET-MEM:   "alternate": {
// ASYNC-RET-MEM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-RET-MEM:   "consequent": {
// ASYNC-RET-MEM-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-RET-MEM:     "body": {
// ASYNC-RET-MEM-NEXT:       "type": "MemberExpression",
// ASYNC-RET-MEM:     "returnType": {
// ASYNC-RET-MEM-NEXT:       "type": "TypeAnnotation",
// ASYNC-RET-MEM:     "async": true

// ASYNC-INNER-COND: "type": "ConditionalExpression",
// ASYNC-INNER-COND:   "alternate": {
// ASYNC-INNER-COND-NEXT:     "type": "NumericLiteral",
// ASYNC-INNER-COND:   "consequent": {
// ASYNC-INNER-COND-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-INNER-COND:     "body": {
// ASYNC-INNER-COND-NEXT:       "type": "ConditionalExpression",

// SYNC-TWO-PARAMS: "type": "ConditionalExpression",
// SYNC-TWO-PARAMS:   "consequent": {
// SYNC-TWO-PARAMS-NEXT:     "type": "ArrowFunctionExpression",
// SYNC-TWO-PARAMS:     "params": [
// SYNC-TWO-PARAMS:       "name": "x"
// SYNC-TWO-PARAMS:       "name": "y"

// LEN-2: 2
// BAD-ASYNC-PARAM: error:

// JSX-COND-ARROW: "type": "ConditionalExpression",
// JSX-COND-ARROW:   "consequent": {
// JSX-COND-ARROW-NEXT:     "type": "ArrowFunctionExpression",
// JSX-COND-ARROW:     "returnType": {

// JSX-ALT-ARROW: "type": "ConditionalExpression",
// JSX-ALT-ARROW:   "alternate": {
// JSX-ALT-ARROW-NEXT:     "type": "ArrowFunctionExpression",
// JSX-ALT-ARROW:     "returnType": {

// CASE-LEX: <stdin>:1:19: error: invalid numeric literal
// CASE-LEX-NOT: invalid numeric literal
// CASE-LEX: Emitted 2 errors. exiting.
// CASE-SUPER: <stdin>:1:35: error: cannot use 'new' with 'super()'
// CASE-SUPER: Emitted 1 errors. exiting.
// CASE-TYPED-SUPER: <stdin>:1:37: error: cannot use 'new' with 'super()'
// CASE-TYPED-SUPER: Emitted 1 errors. exiting.
// CASE-NO-DUP-ERR: <stdin>:1:24: error: invalid numeric literal
// CASE-NO-DUP-ERR-NOT: invalid numeric literal
// CASE-NO-DUP-ERR: <stdin>:1:43: error: cannot use 'new' with 'super()'
// CASE-NO-DUP-ERR: Emitted 2 errors. exiting.
// ARROW-NO-DUP-LEX: <stdin>:1:17: error: unrecognized Unicode character \u1
// ARROW-NO-DUP-LEX-NOT: unrecognized Unicode character
// ARROW-NO-DUP-LEX: <stdin>:1:34: error: Constructor calls may not contain an optional chain
// ARROW-NO-DUP-LEX: Emitted 2 errors. exiting.
// NESTED-ARROW-SUPER: <stdin>:1:35: error: cannot use 'new' with 'super()'
// NESTED-ARROW-SUPER: Emitted 1 errors. exiting.
// CURRIED-ALT: "type": "ConditionalExpression",
// ASYNC-COMMA-ARG: "type": "ConditionalExpression",
// ASYNC-COMMA-ARG:   "alternate": {
// ASYNC-COMMA-ARG-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-COMMA-ARG:   "consequent": {
// ASYNC-COMMA-ARG-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-COMMA-ARG:     "async": true
// CURRIED-ALT:   "alternate": {
// CURRIED-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CURRIED-ALT:     "body": {
// CURRIED-ALT-NEXT:       "type": "ArrowFunctionExpression",
// CURRIED-ALT:   "consequent": {
// CURRIED-ALT-NEXT:     "type": "Identifier",
// CURRIED-ARROW-ALT: "type": "ConditionalExpression",
// CURRIED-ARROW-ALT:   "alternate": {
// CURRIED-ARROW-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CURRIED-ARROW-ALT:     "body": {
// CURRIED-ARROW-ALT-NEXT:       "type": "ArrowFunctionExpression",
// CURRIED-ARROW-ALT:   "consequent": {
// CURRIED-ARROW-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CASE-BODY-COMMA: "type": "SwitchCase",
// CASE-BODY-COMMA:   "test": {
// CASE-BODY-COMMA-NEXT:     "type": "Identifier",
// CASE-BODY-COMMA:   "consequent": [
// CASE-BODY-COMMA:     "type": "SequenceExpression",
// NESTED-ASYNC-CONSEQ: "type": "ConditionalExpression",
// NESTED-ASYNC-CONSEQ:   "alternate": {
// NESTED-ASYNC-CONSEQ-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-ASYNC-CONSEQ:   "consequent": {
// NESTED-ASYNC-CONSEQ-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-ASYNC-CONSEQ:     "body": {
// NESTED-ASYNC-CONSEQ-NEXT:       "type": "ArrowFunctionExpression",
// NESTED-ASYNC-CONSEQ:       "async": true
// TYPEOF-FN-NOT: CALL
// TYPEOF-FN: function
// CASE-PREFIX-LEX: <stdin>:1:19: error: invalid numeric literal
// CASE-PREFIX-LEX-NOT: invalid numeric literal
// CASE-PREFIX-LEX: Emitted 1 errors. exiting.
// CASE-PREFIX-OPT: error: Constructor calls may not contain an optional chain
// CASE-PREFIX-OPT: Emitted 1 errors. exiting.
// CASE-PREFIX-VAR: error: Variance can only be used with labeled tuple elements
// CASE-PREFIX-VAR: Emitted 1 errors. exiting.
// CASE-TAIL-NO-DUP: <stdin>:1:32: error: invalid numeric literal
// CASE-TAIL-NO-DUP-NOT: invalid numeric literal
// CASE-TAIL-NO-DUP: Emitted 1 errors. exiting.
// CHAIN-ARROW: "type": "ConditionalExpression",
// CHAIN-ARROW:   "alternate": {
// CHAIN-ARROW-NEXT:     "type": "ArrowFunctionExpression",
// CHAIN-ARROW:   "consequent": {
// CHAIN-ARROW-NEXT:     "type": "ArrowFunctionExpression",
// CHAIN-ARROW:     "body": {
// CHAIN-ARROW-NEXT:       "type": "ArrowFunctionExpression",
// CHAIN-ARROW:       "body": {
// CHAIN-ARROW-NEXT:         "type": "Identifier",
// CHAIN-ARROW-ALT: "type": "ConditionalExpression",
// CHAIN-ARROW-ALT:   "alternate": {
// CHAIN-ARROW-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CHAIN-ARROW-ALT:     "body": {
// CHAIN-ARROW-ALT-NEXT:       "type": "ArrowFunctionExpression",
// CHAIN-ARROW-ALT:   "consequent": {
// CHAIN-ARROW-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CHAIN-ARROW-ALT:     "body": {
// CHAIN-ARROW-ALT-NEXT:       "type": "Identifier",
// ARROW-INNER-COND: "type": "ConditionalExpression",
// ARROW-INNER-COND:   "alternate": {
// ARROW-INNER-COND-NEXT:     "type": "NumericLiteral",
// ARROW-INNER-COND:   "consequent": {
// ARROW-INNER-COND-NEXT:     "type": "ArrowFunctionExpression",
// ARROW-INNER-COND:     "body": {
// ARROW-INNER-COND-NEXT:       "type": "ConditionalExpression",
// NESTED-EXCL-COND: "type": "ConditionalExpression",
// NESTED-EXCL-COND:   "alternate": {
// NESTED-EXCL-COND-NEXT:     "type": "ArrowFunctionExpression",
// NESTED-EXCL-COND:     "body": {
// NESTED-EXCL-COND-NEXT:       "type": "ConditionalExpression",
// NESTED-EXCL-COND:   "consequent": {
// NESTED-EXCL-COND-NEXT:     "type": "ArrowFunctionExpression",
// TRIPLE-TYPED-COND: "type": "ConditionalExpression",
// TRIPLE-TYPED-COND:   "alternate": {
// TRIPLE-TYPED-COND-NEXT:     "type": "NumericLiteral",
// TRIPLE-TYPED-COND:   "consequent": {
// TRIPLE-TYPED-COND-NEXT:     "type": "ConditionalExpression",
// TRIPLE-TYPED-COND:     "alternate": {
// TRIPLE-TYPED-COND-NEXT:       "type": "ArrowFunctionExpression",
// CASE-COMMA-TWO-TYPED: "type": "SwitchCase",
// CASE-COMMA-TWO-TYPED:   "test": {
// CASE-COMMA-TWO-TYPED-NEXT:     "type": "SequenceExpression",
// CASE-COMMA-TWO-TYPED:     "expressions": [
// CASE-COMMA-TWO-TYPED:       "type": "ArrowFunctionExpression",
// CASE-COMMA-TWO-TYPED:       "type": "ArrowFunctionExpression",
// CASE-COMMA-TWO-TYPED:   "consequent": [
// CASE-COMMA-TWO-TYPED:     "type": "ArrowFunctionExpression",
// DEEP-EXCL-SUPER: error: cannot use 'new' with 'super()'
// DEEP-EXCL-SUPER: Emitted 1 errors. exiting.
// TRIPLE-COND-ID: "type": "ConditionalExpression",
// TRIPLE-COND-ID:   "alternate": {
// TRIPLE-COND-ID-NEXT:     "type": "NumericLiteral",
// TRIPLE-COND-ID:   "consequent": {
// TRIPLE-COND-ID-NEXT:     "type": "ConditionalExpression",
// TRIPLE-COND-ID:     "consequent": {
// TRIPLE-COND-ID-NEXT:       "type": "ConditionalExpression",
// TRIPLE-COND-ID:       "alternate": {
// TRIPLE-COND-ID-NEXT:         "type": "ArrowFunctionExpression",
// TRIPLE-COND-ID:       "consequent": {
// TRIPLE-COND-ID-NEXT:         "type": "Identifier",
// CASE-NESTED-COND: "type": "SwitchCase",
// CASE-NESTED-COND:   "test": {
// CASE-NESTED-COND-NEXT:     "type": "ConditionalExpression",
// CASE-NESTED-COND:     "consequent": {
// CASE-NESTED-COND-NEXT:       "type": "ConditionalExpression",
// CASE-NESTED-COND:       "alternate": {
// CASE-NESTED-COND-NEXT:         "type": "ArrowFunctionExpression",
// TYPED-ARROW-COND: "type": "ConditionalExpression",
// TYPED-ARROW-COND:   "alternate": {
// TYPED-ARROW-COND-NEXT:     "type": "ArrowFunctionExpression",
// TYPED-ARROW-COND:   "consequent": {
// TYPED-ARROW-COND-NEXT:     "type": "ArrowFunctionExpression",
// TYPED-ARROW-COND:     "returnType": {
// GENERIC-ARROW-COND: "type": "ConditionalExpression",
// GENERIC-ARROW-COND:   "alternate": {
// GENERIC-ARROW-COND-NEXT:     "type": "ArrowFunctionExpression",
// GENERIC-ARROW-COND:   "consequent": {
// GENERIC-ARROW-COND-NEXT:     "type": "ArrowFunctionExpression",
// GENERIC-ARROW-COND:     "typeParameters": {
// CALL-ASYNC-ALT: "type": "ConditionalExpression",
// CALL-ASYNC-ALT:   "alternate": {
// CALL-ASYNC-ALT-NEXT:     "type": "ArrowFunctionExpression",
// CALL-ASYNC-ALT:   "consequent": {
// CALL-ASYNC-ALT-NEXT:     "type": "CallExpression",
// ASYNC-CALL-COND: "type": "ConditionalExpression",
// ASYNC-CALL-COND:   "alternate": {
// ASYNC-CALL-COND-NEXT:     "type": "ArrowFunctionExpression",
// ASYNC-CALL-COND:   "consequent": {
// ASYNC-CALL-COND-NEXT:     "type": "ConditionalExpression",
// ASYNC-CALL-COND:     "test": {
// ASYNC-CALL-COND-NEXT:       "type": "CallExpression",
// CASE-COMMA-RANGE: "type": "SwitchCase",
// CASE-COMMA-RANGE:   "test": {
// CASE-COMMA-RANGE-NEXT:     "type": "SequenceExpression",
// CASE-COMMA-RANGE:     ],
// CASE-COMMA-RANGE-NEXT:     "range": [
// CASE-COMMA-RANGE-NEXT:       18,
// CASE-COMMA-RANGE-NEXT:       24
// OPT-CHAIN-ONLY: error: Constructor calls may not contain an optional chain
// OPT-CHAIN-ONLY: Emitted 1 errors. exiting.
// CASE-EXCL-PREFIX-ERR: error: invalid numeric literal
// CASE-EXCL-PREFIX-ERR: error: cannot use 'new' with 'super()'
// CASE-EXCL-PREFIX-ERR: Emitted 2 errors. exiting.
// CASE-EXCL-PREFIX-FIRST: error: invalid numeric literal
// CASE-EXCL-PREFIX-FIRST: Emitted 1 errors. exiting.
// EMPTY-ARROW-BODY: error: invalid empty parentheses '( )'
// TRAILING-COMMA-BODY: error: expression expected after ','
// MULTI-SEP-COND: "type": "ConditionalExpression",
// MULTI-SEP-COND:   "alternate": {
// MULTI-SEP-COND-NEXT:     "type": "ArrowFunctionExpression",
// MULTI-SEP-COND:     "name": "e"
// MULTI-SEP-COND:   "consequent": {
// MULTI-SEP-COND-NEXT:     "type": "ArrowFunctionExpression",
// MULTI-SEP-COND:     "body": {
// MULTI-SEP-COND-NEXT:       "type": "ConditionalExpression",
// MULTI-SEP-COND:       "alternate": {
// MULTI-SEP-COND-NEXT:         "type": "ArrowFunctionExpression",
// MULTI-SEP-COND:         "name": "c"
// MULTI-SEP-COND:       "consequent": {
// MULTI-SEP-COND-NEXT:         "type": "Identifier",
// MULTI-SEP-COND-NEXT:         "name": "b"
// MULTI-SEP-NESTED: "type": "ConditionalExpression",
// MULTI-SEP-NESTED:   "alternate": {
// MULTI-SEP-NESTED-NEXT:     "type": "ArrowFunctionExpression",
// MULTI-SEP-NESTED:     "name": "f"
// MULTI-SEP-NESTED:   "consequent": {
// MULTI-SEP-NESTED-NEXT:     "type": "ConditionalExpression",
// MULTI-SEP-NESTED:     "alternate": {
// MULTI-SEP-NESTED-NEXT:       "type": "ArrowFunctionExpression",
// MULTI-SEP-NESTED:       "name": "d"
// MULTI-SEP-NESTED:     "consequent": {
// MULTI-SEP-NESTED-NEXT:       "type": "ArrowFunctionExpression",
// MULTI-SEP-NESTED:       "name": "b"
// MULTI-SEP-CASE: "type": "SwitchCase",
// MULTI-SEP-CASE:   "test": {
// MULTI-SEP-CASE-NEXT:     "type": "ArrowFunctionExpression",
// MULTI-SEP-CASE:     "body": {
// MULTI-SEP-CASE-NEXT:       "type": "ConditionalExpression",
// MULTI-SEP-CASE:   "consequent": [
// MULTI-SEP-CASE:     "type": "ArrowFunctionExpression",
// MULTI-SEP-CASE:     "name": "e"
// SIMPLE-T-NESTED: "type": "ConditionalExpression",
// SIMPLE-T-NESTED:   "alternate": {
// SIMPLE-T-NESTED-NEXT:     "type": "NumericLiteral",
// SIMPLE-T-NESTED-NEXT:     "value": 2
// SIMPLE-T-NESTED:   "consequent": {
// SIMPLE-T-NESTED-NEXT:     "type": "ConditionalExpression",
// SIMPLE-T-NESTED:     "alternate": {
// SIMPLE-T-NESTED-NEXT:       "type": "ArrowFunctionExpression",
// SIMPLE-T-NESTED:       "name": "T"
// SIMPLE-T-NESTED:       "type": "ArrowFunctionExpression",
// SIMPLE-T-NESTED:       "name": "b"
// SIMPLE-T-NESTED:     "consequent": {
// SIMPLE-T-NESTED-NEXT:       "type": "Identifier",
// SIMPLE-T-NESTED-NEXT:       "name": "a"
// SIMPLE-T-MEM: "type": "ConditionalExpression",
// SIMPLE-T-MEM:   "alternate": {
// SIMPLE-T-MEM-NEXT:     "type": "NumericLiteral",
// SIMPLE-T-MEM-NEXT:     "value": 2
// SIMPLE-T-MEM:   "consequent": {
// SIMPLE-T-MEM-NEXT:     "type": "ConditionalExpression",
// SIMPLE-T-MEM:     "alternate": {
// SIMPLE-T-MEM-NEXT:       "type": "ArrowFunctionExpression",
// SIMPLE-T-MEM:       "name": "c"
// SIMPLE-T-MEM:     "consequent": {
// SIMPLE-T-MEM-NEXT:       "type": "ArrowFunctionExpression",
// SIMPLE-T-MEM:       "name": "a"
// SIMPLE-T-MEM:       "type": "MemberExpression",
// SIMPLE-T-CASE: "type": "SwitchCase",
// SIMPLE-T-CASE:   "test": {
// SIMPLE-T-CASE-NEXT:     "type": "ConditionalExpression",
// SIMPLE-T-CASE:     "alternate": {
// SIMPLE-T-CASE-NEXT:       "type": "NumericLiteral",
// SIMPLE-T-CASE-NEXT:       "value": 2
// SIMPLE-T-CASE:   "consequent": [
// SIMPLE-T-CASE:     "name": "foo"
// SIMPLE-T-IN-CAST: "type": "TypeCastExpression",
// SIMPLE-T-IN-CAST:   "expression": {
// SIMPLE-T-IN-CAST-NEXT:     "type": "CallExpression",
// SIMPLE-T-IN-CAST:     "type": "ConditionalExpression",
// SIMPLE-T-IN-CAST:     "value": 2
// PRESERVE-CASE-AST: "type": "SwitchCase",
// PRESERVE-CASE-AST:   "test": {
// PRESERVE-CASE-AST-NEXT:     "type": "ConditionalExpression",
// PRESERVE-CASE-AST:     "alternate": {
// PRESERVE-CASE-AST-NEXT:       "type": "ArrowFunctionExpression",
// PRESERVE-CASE-AST:       "name": "b"
// PRESERVE-CASE-AST:     "consequent": {
// PRESERVE-CASE-AST-NEXT:       "type": "ArrowFunctionExpression",
// PRESERVE-CASE-AST:       "name": "a"
// PRESERVE-CASE-AST:       "returnType": {
// PRESERVE-CASE-AST:         "name": "U"
// PRESERVE-SEQ-AST-NOT: "type": "TypeCastExpression"
// PRESERVE-SEQ-AST: "type": "SequenceExpression",
// PRESERVE-SEQ-AST:   "type": "ConditionalExpression",
// PRESERVE-SEQ-AST:   "alternate": {
// PRESERVE-SEQ-AST-NEXT:     "type": "Identifier",
// PRESERVE-SEQ-AST-NEXT:     "name": "T"
// PRESERVE-NULL-ALT: "type": "ConditionalExpression",
// PRESERVE-NULL-ALT:   "alternate": {
// PRESERVE-NULL-ALT-NEXT:     "type": "NullLiteral"
// PRESERVE-NULL-ALT:   "consequent": {
// PRESERVE-NULL-ALT-NEXT:     "type": "ArrowFunctionExpression",
// PRESERVE-NULL-ALT:     "type": "ConditionalExpression",
// PRESERVE-NULL-ALT:     "alternate": {
// PRESERVE-NULL-ALT-NEXT:       "type": "ArrowFunctionExpression",
// PRESERVE-NULL-ALT:       "name": "c"
// CASE-PASS2-CLEAN: "type": "SwitchCase",
// CASE-PASS2-CLEAN:   "test": {
// CASE-PASS2-CLEAN-NEXT:     "type": "Identifier",
// CASE-PASS2-CLEAN-NEXT:     "name": "b"
// NO-BOGUS-COLON-NOT: ':' expected
// NO-BOGUS-COLON: error: invalid expression

// TYPED-DEFAULT: "consequent":{"type":"ArrowFunctionExpression","params":[{"type":"AssignmentPattern"
// TYPED-DEFAULT-SAME: "body":{"type":"Identifier","name":"y"},"returnType":

// CASE-TYPED-DEFAULT: "test":{"type":"ArrowFunctionExpression","params":[{"type":"AssignmentPattern"
// CASE-TYPED-DEFAULT-SAME: "body":{"type":"Identifier","name":"y"},"returnType":
