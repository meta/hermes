# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Per-iteration micro-benchmark driver: interpreter, JIT and native.

Each micro marks its iteration count with a `// ITERATIONS` line. The
driver runs copies with N, 2N and 3N iterations under perf stat and
reports the per-iteration slope, so setup, boot and warm-up cancel out.
"""

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile

from sampler import (DEFAULT_MAX_RETRIES, Sampler, SampleError,
                     require_perf)

MARKER = "// ITERATIONS"
WHOLE_RUN = "// WHOLE-RUN"
ALL_MODES = ["interp", "jit", "native"]
LINEARITY_TOLERANCE = 0.03
MAX_DOUBLINGS = 2
JIT_OK = re.compile(r"JIT successfully compiled FunctionID \d+, 'kernel'")


class MicroError(Exception):
    """A micro failed a check or a run."""


def _marker_lines(src):
    return [i for i, l in enumerate(src.splitlines(True)) if MARKER in l]


def base_iterations(src):
    """Return the number on the single ITERATIONS line."""
    lines = src.splitlines(True)
    idx = _marker_lines(src)
    if len(idx) != 1:
        raise ValueError("expected exactly one %s line, got %d" % (MARKER, len(idx)))
    m = re.search(r"=\s*(\d+)\s*;\s*//", lines[idx[0]])
    if not m:
        raise ValueError("%s line must read `= <digits>; %s`" % (MARKER, MARKER))
    return int(m.group(1))


def make_copy(src, mult):
    """Return src with the ITERATIONS number multiplied by mult."""
    n = base_iterations(src)
    lines = src.splitlines(True)
    i = _marker_lines(src)[0]
    lines[i] = re.sub(
        r"(=\s*)\d+(\s*;\s*//)",
        lambda m: m.group(1) + str(n * mult) + m.group(2),
        lines[i], count=1)
    return "".join(lines)


def _spread(vals):
    return max(vals) - min(vals)


def cell_stats(runs, n):
    """Slopes, spreads and linearity of one cell from its samples.

    runs maps the multiple (1, 2, 3) to the samples taken at that count;
    n is the iteration count of the multiple-1 copy.
    """
    out = {"nonlinear": False, "cyc_nonlinear": False}
    for key, attr in (("ins", "instructions"), ("cyc", "cycles")):
        v = {k: [getattr(s, attr) for s in runs[k]] for k in (1, 2, 3)}
        slope = (min(v[2]) - min(v[1])) / n
        out[key] = slope
        out[key + "_spread"] = (_spread(v[1]) + _spread(v[2])) / n
        slope23 = (min(v[3]) - min(v[2])) / n
        if abs(slope23 - slope) > LINEARITY_TOLERANCE * abs(slope):
            # Only instructions decide; cycles are reported.
            out["nonlinear" if key == "ins" else "cyc_nonlinear"] = True
    return out


def _tool(build, name):
    return os.path.join(build, "bin", name)


def _run(cmd):
    return subprocess.run(
        cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
    )


def _kernel_section(dump):
    lines = dump.splitlines()
    start = next(
        (i for i, l in enumerate(lines) if l.startswith("Function<kernel>(")),
        None,
    )
    if start is None:
        raise MicroError("no function named kernel in the bytecode")
    out = []
    for l in lines[start + 1:]:
        if l.startswith("Function<") or l.startswith("Debug filename"):
            break
        out.append(l)
    return out


_LABEL = re.compile(r"^(L\d+):\s*$")
_INSN = re.compile(r"^\s+(\w+)\s*(.*)$")


def _innermost_loops(body):
    """Return the instruction lists of the innermost loops of body."""
    labels = {}
    for i, l in enumerate(body):
        m = _LABEL.match(l)
        if m:
            labels[m.group(1)] = i
    ranges = []
    for j, l in enumerate(body):
        m = _INSN.match(l)
        if not m or not m.group(1).startswith("J"):
            continue
        t = re.match(r"(L\d+)\b", m.group(2))
        if t and t.group(1) in labels and labels[t.group(1)] < j:
            ranges.append((labels[t.group(1)], j))
    inner = [
        r for r in ranges
        if not any(o != r and r[0] <= o[0] and o[1] <= r[1] for o in ranges)
    ]
    return [body[a:b + 1] for a, b in inner]


def has_kernel(src):
    """True if the micro defines a function named kernel."""
    return re.search(r"\bfunction\s+kernel\s*\(", src) is not None


def micro_kind(src):
    """Return "marked" or "whole" for a micro, or raise MicroError.

    A micro with a kernel needs both an ITERATIONS marker and an
    EXPECT-LOOP-OPS line. A file is measured whole only if it has no
    kernel and no marker and says so with a `// WHOLE-RUN` line
    (boot-empty); a file with neither a kernel nor that line fails, so a
    typo in `function kernel` cannot turn a micro into a boot run.
    """
    marked = bool(_marker_lines(src))
    whole = any(l.strip() == WHOLE_RUN for l in src.splitlines())
    if not has_kernel(src):
        if marked:
            raise MicroError("has an %s marker but no kernel" % MARKER)
        if not whole:
            raise MicroError(
                "has no kernel and no %s line" % WHOLE_RUN)
        return "whole"
    if whole:
        raise MicroError("has a kernel and a %s line" % WHOLE_RUN)
    if not marked:
        raise MicroError("has a kernel but no %s marker" % MARKER)
    try:
        base_iterations(src)
    except ValueError as e:
        raise MicroError(str(e))
    if not expected_ops(src):
        raise MicroError("has a kernel but no EXPECT-LOOP-OPS line")
    return "marked"


def expected_ops(src):
    """Return the EXPECT-LOOP-OPS entries of a micro."""
    for l in src.splitlines():
        m = re.search(r"//\s*EXPECT-LOOP-OPS:(.*)$", l)
        if m:
            return m.group(1).split()
    return []


def op_matches(entry_op, opcode):
    """True if opcode is entry_op or entry_op plus Short or Long.

    So `GetById` matches `GetByIdShort` and `GetByIdLong`, but `Add`
    does not match `AddN`, nor `Call` match `CallBuiltin`.
    """
    return opcode in (entry_op, entry_op + "Short", entry_op + "Long")


def check_ops(build, micro):
    """Return the EXPECT-LOOP-OPS entries missing from kernel's loop."""
    with open(micro) as f:
        src = f.read()
    if micro_kind(src) == "whole":
        return []
    r = _run([_tool(build, "hermesc"), "-O", "-Xes6-block-scoping",
              "-dump-bytecode", micro])
    if r.returncode != 0:
        raise MicroError("hermesc failed:\n" + r.stderr)
    loops = _innermost_loops(_kernel_section(r.stdout))
    missing = []
    for entry in expected_ops(src):
        op, _, operand = entry.partition(":")
        want = operand if operand else None
        found = False
        for loop in loops:
            for l in loop:
                m = _INSN.match(l)
                if m and op_matches(op, m.group(1)) and (
                    want is None or want in m.group(2)
                ):
                    found = True
        if not found:
            missing.append(entry)
    return missing


class Prepared:
    """Compiled copies of one micro for one build, made on demand."""

    def __init__(self, build, micro, src, tmp, tag):
        self.build, self.micro, self.src = build, micro, src
        self.tmp, self.tag = tmp, tag
        self.cache = {}

    def artifact(self, mult, native):
        key = (mult, native)
        if key in self.cache:
            return self.cache[key]
        base = os.path.join(self.tmp, "%s-x%d" % (self.tag, mult))
        js = base + ".js"
        # Written even if it exists: micros with the same file name share a
        # tag, and each must compile its own source.
        with open(js, "w") as f:
            f.write(make_copy(self.src, mult) if mult else self.src)
        if native:
            out = base + ".exe"
            cmd = [_tool(self.build, "shermes"), "-O", "-Xes6-block-scoping",
                   "-o", out, js]
        else:
            out = base + ".hbc"
            cmd = [_tool(self.build, "hermesc"), "-O", "-Xes6-block-scoping",
                   "-emit-binary", "-out", out, js]
        r = _run(cmd)
        if r.returncode != 0:
            raise MicroError("compile failed: %s\n%s" % (cmd[0], r.stderr))
        self.cache[key] = out
        return out

    def command(self, mode, mult):
        if mode == "native":
            return [self.artifact(mult, True)]
        hbc = self.artifact(mult, False)
        flag = "-Xjit=off" if mode == "interp" else "-Xjit"
        return [_tool(self.build, "hermes"), flag, "-Xes6-block-scoping", hbc]


def check_jit_compiled(prep):
    """Raise MicroError unless kernel is JIT-compiled in the 1x copy."""
    hbc = prep.artifact(1 if prep.marked else 0, False)
    r = _run([_tool(prep.build, "hermes"), "-Xjit", "-Xdump-jitcode=1",
              "-Xes6-block-scoping", hbc])
    if r.returncode != 0:
        raise MicroError("run failed:\n" + r.stderr + r.stdout)
    if not JIT_OK.search(r.stdout + r.stderr):
        raise MicroError("kernel was not JIT-compiled")


def _micro_check(micro):
    """The stdout check of a marked micro's runs: a `<name>: <ms>` line.

    The micros throw on a wrong checksum (exit status 1, which the
    sampler rejects whatever the machine load); this also rejects a run
    that exits 0 without printing the result line, kept or discarded.
    """
    want = re.compile(r"^[\w.-]+: \d+$")

    def check(stdout):
        lines = stdout.splitlines()
        if not lines or not want.match(lines[-1]):
            return "expected '<name>: <ms>', got %r" % stdout.strip()
        return None

    return check


def measure(preps, cells, sampler, rounds, mult, n):
    """Take rounds of samples for cells at multiples mult*{1,2,3}."""
    builds = list(dict.fromkeys(b for b, _ in cells))
    runs = {c: {1: [], 2: [], 3: []} for c in cells}
    for r in range(1, rounds + 1):
        for b in rotated(builds, r):
            for (cb, mode) in cells:
                if cb != b:
                    continue
                for c in (1, 2, 3):
                    cmd = preps[b].command(mode, mult * c)
                    label = "%s %s %s x%d" % (
                        os.path.basename(preps[b].micro), b, mode, mult * c)
                    runs[(cb, mode)][c].append(sampler.sample(
                        cmd, label, check=_micro_check(preps[b].micro)))
    return {c: cell_stats(runs[c], n) for c in cells}


def rotated(builds, r):
    """The builds in the order of round r (1-based): rotated by r."""
    if not builds:
        return []
    k = r % len(builds)
    return builds[k:] + builds[:k]


def measure_whole(preps, cells, sampler, rounds):
    """Whole-run numbers of the single copy for files without a marker."""
    builds = list(dict.fromkeys(b for b, _ in cells))
    best = {}
    for r in range(1, rounds + 1):
        for b in rotated(builds, r):
            for (cb, mode) in cells:
                if cb != b:
                    continue
                s = sampler.sample(preps[b].command(mode, 0),
                                   "%s %s %s" % (preps[b].micro, b, mode))
                best.setdefault((b, mode), []).append(s)
    out = {}
    for c, ss in best.items():
        ins = [s.instructions for s in ss]
        cyc = [s.cycles for s in ss]
        out[c] = {"ins": min(ins), "cyc": min(cyc),
                  "ins_spread": max(ins) - min(ins),
                  "cyc_spread": max(cyc) - min(cyc), "nonlinear": False,
                  "cyc_nonlinear": False}
    return out


def run_micro(micro, builds, modes, rounds, sampler, tmp):
    """Measure one micro; return {(build, mode): stats}."""
    with open(micro) as f:
        src = f.read()
    marked = micro_kind(src) == "marked"
    is_boot = not marked
    if not is_boot:
        for b in builds:
            missing = check_ops(b, micro)
            if missing:
                raise MicroError("ops missing from kernel loop: %s" % missing)
    preps = {}
    for i, b in enumerate(builds):
        preps[b] = Prepared(
            b, micro, src, tmp, "%s-%d" % (os.path.basename(micro), i))
        preps[b].marked = marked
    cells = [(b, m) for b in builds for m in modes
             if not (m == "native" and is_boot)]
    if not cells:
        return {}  # e.g. native mode over a whole-run file: nothing to do
    if not is_boot and "jit" in modes:
        for b in builds:
            check_jit_compiled(preps[b])
    if not marked:
        return measure_whole(preps, cells, sampler, rounds)
    n = base_iterations(src)
    results = {}
    pending, mult = list(cells), 1
    for attempt in range(MAX_DOUBLINGS + 1):
        stats = measure(preps, pending, sampler, rounds, mult, n * mult)
        pending = [c for c in pending if stats[c]["nonlinear"]]
        for c, s in stats.items():
            if not s["nonlinear"]:
                results[c] = s
        if not pending:
            return results
        mult *= 2
    raise MicroError("nonlinear after doubling: %s" % pending)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build", action="append", required=True)
    ap.add_argument("--mode", action="append", choices=ALL_MODES)
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--json")
    ap.add_argument("--max-other-cores", type=float, default=1.6)
    ap.add_argument("--max-retries", type=int, default=DEFAULT_MAX_RETRIES,
                    help="busy-machine retries per sample, 2 s apart")
    ap.add_argument("--check-ops-only", action="store_true")
    ap.add_argument("micros", nargs="+", metavar="MICRO.js")
    args = ap.parse_args()
    modes = args.mode or ALL_MODES

    failed, rows = False, []
    if args.check_ops_only:
        for m in args.micros:
            for b in args.build:
                try:
                    miss = check_ops(b, m)
                except MicroError as e:
                    miss = [str(e)]
                if miss:
                    failed = True
                    print("%s: missing %s" % (m, miss), file=sys.stderr)
        return 1 if failed else 0

    try:
        require_perf()
    except SampleError as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    sampler = Sampler(max_other_cores=args.max_other_cores,
                      max_retries=args.max_retries)
    with tempfile.TemporaryDirectory() as tmp:
        for m in args.micros:
            try:
                res = run_micro(m, args.build, modes, args.rounds, sampler, tmp)
            except (MicroError, SampleError) as e:
                failed = True
                print("FAIL %s: %s" % (m, e), file=sys.stderr)
                continue
            for (b, mode), s in sorted(res.items()):
                rows.append({"micro": os.path.basename(m), "build": b,
                             "mode": mode, **s})
    print("%-28s %-24s %-7s %14s %12s %14s %12s" % (
        "micro", "build", "mode", "ins/iter", "ins_spread",
        "cyc/iter", "cyc_spread") + " cyc_nonlinear")
    for r in rows:
        print("%-28s %-24s %-7s %14.2f %12.2f %14.2f %12.2f" % (
            r["micro"], os.path.basename(r["build"].rstrip("/")), r["mode"],
            r["ins"], r["ins_spread"], r["cyc"], r["cyc_spread"])
            + (" yes" if r["cyc_nonlinear"] else " no"))
    if args.json:
        with open(args.json, "w") as f:
            json.dump(rows, f, indent=2)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
