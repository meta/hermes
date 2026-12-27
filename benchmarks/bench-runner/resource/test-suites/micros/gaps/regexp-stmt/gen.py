#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Split Octane RegExp's run blocks into single statements.

gen.py --out DIR [--octane PATH] copies the benchmark source to
DIR/regexp.js and writes DIR/stmts.json: [{id, block, loop, K, stmt}].
Every later step reads DIR/regexp.js, never the original, so all passes
see the same input. source() builds a file that runs one statement's
loop R times after the benchmark's own setup (deterministic RNG, new
RegExpBenchmark()) and prints "OK <sum>", where sum accumulates over all
R repetitions. A statement that does not add to `sum` itself (it only
calls .match()) is wrapped as `sum += __chk(EXPR);` so its result is
checked too: __chk maps null to 0, booleans to 0 or 1, numbers to
themselves, strings and arrays to their length."""

import argparse
import json
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# gaps/regexp-stmt -> repo root is seven levels up from this directory.
DEFAULT_OCTANE = os.path.join(
    HERE, *[os.pardir] * 7, "benchmarks", "octane", "regexp.js"
)


def parse(src):
    """Return the statements of every run block of the benchmark source."""
    stmts = []
    for m in re.finditer(
        r"  function runBlock(\d+)\(\) \{\n(.*?)\n    return sum;\n  \}",
        src,
        re.S,
    ):
        block = int(m.group(1))
        for li, lm in enumerate(
            re.finditer(
                r"    for \(var i = 0; i < (\d+); i\+\+\) \{\n(.*?)\n    \}",
                m.group(2),
                re.S,
            )
        ):
            for line in lm.group(2).splitlines():
                if line.strip():
                    stmts.append(
                        {
                            "id": len(stmts),
                            "block": block,
                            "loop": li,
                            "K": int(lm.group(1)),
                            "stmt": line.strip(),
                        }
                    )
    return stmts


def load(directory):
    """Return (source, statements) from a directory gen.py wrote."""
    with open(os.path.join(directory, "regexp.js")) as f:
        src = f.read()
    with open(os.path.join(directory, "stmts.json")) as f:
        return src, json.load(f)


CHK = (
    "function __chk(v) { if (v === null) return 0;"
    " if (typeof v === 'boolean') return v ? 1 : 0;"
    " if (typeof v === 'number') return v; return v.length; }"
)


def checked_body(text):
    """The statement, made to add to `sum` if it does not already."""
    if re.search(r"\bsum\b", text):
        return text
    return "sum += __chk(%s);" % text.rstrip().rstrip(";")


def source(src, stmt, R):
    """The benchmark with RunSuites removed and a function that runs one
    statement's loop R times, called after the benchmark's own setup. With
    stmt None the function does nothing (the setup-only file)."""
    body = checked_body(stmt["stmt"]) if stmt else ""
    K = stmt["K"] if stmt else 0
    inj = (
        "  this.one = function () { var sum = 0; %s\n"
        "    for (var r = 0; r < %d; r++) "
        "for (var i = 0; i < %d; i++) { %s }\n"
        "    return sum; };\n  this.run = run;\n}" % (CHK, R, K, body)
    )
    s = src.replace("  this.run = run;\n}", inj, 1)
    if "this.one" not in s:
        raise ValueError("regexp.js has no 'this.run = run;' to extend")
    s = s[: s.rindex("BenchmarkSuite.RunSuites({")]
    return (
        s
        + "\nBenchmarkSuite.ResetRNG(); var B = new RegExpBenchmark();\n"
        + "print('OK ' + B.one());\n"
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", required=True, help="output directory")
    ap.add_argument(
        "--octane",
        default=DEFAULT_OCTANE,
        help="Octane regexp.js (default: the repo's benchmarks/octane)",
    )
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    with open(args.octane) as f:
        stmts = parse(f.read())
    shutil.copyfile(args.octane, os.path.join(args.out, "regexp.js"))
    with open(os.path.join(args.out, "stmts.json"), "w") as f:
        json.dump(stmts, f, indent=0)
    print(len(stmts), "statements")


if __name__ == "__main__":
    sys.exit(main())
