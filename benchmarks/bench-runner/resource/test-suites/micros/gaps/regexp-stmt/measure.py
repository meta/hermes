#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Measure every Octane RegExp statement on its own.

measure.py --dir DIR --hermes-bin DIR [--ibex-bin DIR] [--rounds 5] MODE

pass1: run each statement 5 times on every engine given (instructions
       only) to estimate its cost per repetition; writes DIR/pass1.json,
       after every statement, so a run that dies keeps its progress
       (pass2 then refuses the incomplete file).
pass2: choose R so each engine does at least about TARGET instructions
       of statement work (R is the larger of the engines' choices),
       compile for the engines, then measure serially, `rounds`
       rounds, the engines' order rotated per round. Per statement and
       engine it stores, for cycles and instructions, the cost per loop
       (min(run) - min(setup)) / R and the spread
       (range(run) + range(setup)) / R. Writes DIR/results.json after
       every round (from the rounds done so far).

Compilation runs in parallel; every measured run (pass1's calibration
included) runs serially through the Sampler, which waits for a quiet
machine. Each run must exit 0 and print "OK <sum>" with sum equal to R
times the statement's one-loop checksum (profile.json); the setup-only
file must print "OK 0". Otherwise the exit status is 1 and the message
names the statement and engine.

A busy machine is waited out: a sample is retried every 2 s, up to
--max-retries times (default 900, 30 minutes)."""

import argparse
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, os.pardir))
import gen  # noqa: E402
from sampler import (  # noqa: E402
    DEFAULT_MAX_RETRIES, Sampler, SampleError, require_perf)

# Hermes instructions of statement work per measured run.
TARGET = 150e6
MAX_R = 200000
# pass1's repetitions per statement.
PASS1_R = 5


class MeasureError(Exception):
    """A statement's output was wrong or a tool failed."""


def choose_reps(per_rep):
    """The repetition count giving about TARGET instructions of work."""
    return max(1, min(MAX_R, round(TARGET / per_rep)))


class Tools:
    """The engines' commands for one run of measure.py."""

    def __init__(self, hermes_bin, ibex_bin):
        self.hermes_bin = hermes_bin
        self.ibex_bin = ibex_bin
        self.engines = ["h"] + (["i"] if ibex_bin else [])

    def compile(self, directory, tag, text, engines):
        js = os.path.join(directory, "f", tag + ".js")
        with open(js, "w") as f:
            f.write(text)
        base = js[:-3]
        try:
            if "h" in engines:
                subprocess.run(
                    [os.path.join(self.hermes_bin, "hermesc"), "-O",
                     "-Xes6-block-scoping", "-emit-binary",
                     "-out", base + ".hbc", js],
                    check=True, capture_output=True, text=True,
                )  # fmt: skip
            if "i" in engines:
                subprocess.run(
                    [os.path.join(self.ibex_bin, "ibex3c"), js, "--script",
                     "-o", base + ".ibc"],
                    check=True, capture_output=True, text=True,
                )  # fmt: skip
        except subprocess.CalledProcessError as e:
            raise MeasureError(
                "compiling %s: %s" % (tag, (e.stderr or e.stdout).strip())
            )

    def command(self, directory, tag, engine):
        base = os.path.join(directory, "f", tag)
        if engine == "h":
            return [os.path.join(self.hermes_bin, "hermes"), "-Xjit=off",
                    "-Xes6-block-scoping", base + ".hbc"]  # fmt: skip
        return [os.path.join(self.ibex_bin, "ibex3"), "--no-lockdown",
                "--max-heap-mb", "512", base + ".ibc"]  # fmt: skip


ENGINE_NAME = {"h": "hermes", "i": "ibex"}


def run_checked(sampler, cmd, who, engine, expected):
    """Sample cmd; its output must be 'OK <expected>'. Return the Sample."""
    label = "%s (%s)" % (who, ENGINE_NAME[engine])

    def check(stdout):
        # Applied to every run, including the ones discarded as busy.
        lines = stdout.split()
        try:
            ok = (len(lines) == 2 and lines[0] == "OK"
                  and float(lines[1]) == expected)
        except ValueError:
            ok = False
        if ok:
            return None
        return "expected 'OK %d', got %r" % (expected, stdout.strip())

    return sampler.sample(cmd, label, check=check)


def expected_sum(prof, st, R):
    """R times the statement's one-loop checksum."""
    p = prof[str(st["id"])]
    if "checksum" not in p:
        raise MeasureError(
            "statement %d: no checksum in profile.json "
            "(run profile_node.py)" % st["id"]
        )
    return R * p["checksum"]


def compile_all(tools, directory, src, jobs, items, engines):
    """Compile [(tag, stmt, R)] in parallel."""
    os.makedirs(os.path.join(directory, "f"), exist_ok=True)

    def one(item):
        tag, st, R = item
        tools.compile(directory, tag, gen.source(src, st, R), engines)

    with ThreadPoolExecutor(jobs) as ex:
        list(ex.map(one, items))


def pass1(args, tools, sampler):
    src, stmts = gen.load(args.dir)
    prof = load_json(args.dir, "profile.json")
    compile_all(tools, args.dir, src, args.jobs,
                [("base", None, 0)]
                + [("p1_%d" % s["id"], s, PASS1_R) for s in stmts],
                tools.engines)  # fmt: skip
    base, per_rep = {}, {e: {} for e in tools.engines}
    for e in tools.engines:
        cmd = tools.command(args.dir, "base", e)
        base[e] = min(
            run_checked(sampler, cmd, "setup", e, 0).instructions
            for _ in range(3)
        )
    path = os.path.join(args.dir, "pass1.json")

    def save():
        # "per_rep" is Hermes's, as before; "per_rep_i" is Ibex's.
        out = {"base_ins": base["h"], "per_rep": per_rep["h"]}
        if "i" in per_rep:
            out["base_ins_i"] = base["i"]
            out["per_rep_i"] = per_rep["i"]
        with open(path, "w") as f:
            json.dump(out, f)

    for st in stmts:
        tag = "p1_%d" % st["id"]
        for e in tools.engines:
            s = run_checked(
                sampler, tools.command(args.dir, tag, e),
                "statement %d" % st["id"], e,
                expected_sum(prof, st, PASS1_R),
            )  # fmt: skip
            per_rep[e][st["id"]] = max(1.0, (s.instructions - base[e])
                                       / PASS1_R)
        save()
        for ext in (".js", ".hbc", ".ibc"):
            p = os.path.join(args.dir, "f", tag + ext)
            if os.path.exists(p):
                os.remove(p)
    save()
    print("pass1 done", len(per_rep["h"]))


def load_json(directory, name):
    with open(os.path.join(directory, name)) as f:
        return json.load(f)


def cost(runs, setups, R, field):
    """(cost per loop, spread) of one field of the run and setup samples."""
    r = [getattr(s, field) for s in runs]
    b = [getattr(s, field) for s in setups]
    return (min(r) - min(b)) / R, (max(r) - min(r) + max(b) - min(b)) / R


def save_results(directory, stmts, reps, runs, setups, engines):
    """Write results.json from the rounds taken so far."""
    out = []
    for st in stmts:
        R = reps[st["id"]]
        rec = {"id": st["id"], "R": R}
        for e in engines:
            for field, key in (("cycles", "cyc"), ("instructions", "ins")):
                c, sp = cost(runs[(st["id"], e)], setups[e], R, field)
                rec["%s_%s" % (e, key)] = c
                rec["%s_%s_spread" % (e, key)] = sp
        out.append(rec)
    with open(os.path.join(directory, "results.json"), "w") as f:
        json.dump({"stmts": out}, f)


def pass2(args, tools, sampler):
    src, stmts = gen.load(args.dir)
    prof = load_json(args.dir, "profile.json")
    p1 = load_json(args.dir, "pass1.json")
    per_rep = {"h": p1["per_rep"]}
    if "i" in tools.engines:
        if "per_rep_i" not in p1:
            raise MeasureError(
                "pass1.json has no Ibex calibration; rerun pass1 with "
                "--ibex-bin"
            )
        per_rep["i"] = p1["per_rep_i"]
    for s in stmts:
        for e in tools.engines:
            if str(s["id"]) not in per_rep[e]:
                raise MeasureError(
                    "pass1.json has no statement %d for %s (an interrupted "
                    "pass1?); rerun pass1" % (s["id"], ENGINE_NAME[e])
                )
    reps = {s["id"]: max(choose_reps(per_rep[e][str(s["id"])])
                         for e in tools.engines) for s in stmts}
    compile_all(tools, args.dir, src, args.jobs,
                [("base", None, 0)]
                + [("s%d" % s["id"], s, reps[s["id"]]) for s in stmts],
                tools.engines)  # fmt: skip
    runs = {(s["id"], e): [] for s in stmts for e in tools.engines}
    setups = {e: [] for e in tools.engines}
    for rnd in range(args.rounds):
        k = rnd % len(tools.engines)
        order = tools.engines[k:] + tools.engines[:k]
        for e in order:
            setups[e].append(
                run_checked(sampler, tools.command(args.dir, "base", e),
                            "setup", e, 0)  # fmt: skip
            )
        for st in stmts:
            for e in order:
                runs[(st["id"], e)].append(
                    run_checked(
                        sampler, tools.command(args.dir, "s%d" % st["id"], e),
                        "statement %d" % st["id"], e,
                        expected_sum(prof, st, reps[st["id"]]),
                    )  # fmt: skip
                )
        save_results(args.dir, stmts, reps, runs, setups, tools.engines)
        print("round %d/%d" % (rnd + 1, args.rounds), flush=True)
    print("pass2 done", len(stmts))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dir", required=True, help="directory of gen.py")
    ap.add_argument("--hermes-bin", required=True,
                    help="directory with hermes and hermesc")  # fmt: skip
    ap.add_argument("--ibex-bin", help="directory with ibex3 and ibex3c")
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--jobs", type=int, default=8,
                    help="parallel compilations")  # fmt: skip
    ap.add_argument("--max-other-cores", type=float, default=1.6,
                    help="busiest the rest of the machine may be")  # fmt: skip
    ap.add_argument("--max-retries", type=int, default=DEFAULT_MAX_RETRIES,
                    help="busy-machine retries per sample, 2 s apart")
    ap.add_argument("mode", choices=["pass1", "pass2"])
    args = ap.parse_args()
    tools = Tools(args.hermes_bin, args.ibex_bin)
    sampler = Sampler(max_other_cores=args.max_other_cores,
                      max_retries=args.max_retries)
    try:
        require_perf()
        {"pass1": pass1, "pass2": pass2}[args.mode](args, tools, sampler)
    except (MeasureError, SampleError) as e:
        print("error: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
