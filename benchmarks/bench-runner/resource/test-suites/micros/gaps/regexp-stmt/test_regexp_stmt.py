# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Tests for the Octane RegExp per-statement harness (unittest)."""

import json
import os
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen  # noqa: E402
import groups  # noqa: E402

FIXTURE = os.path.join(HERE, "fixture")

# Group of each fixture statement, by id.
EXPECTED_GROUP = {
    54: "A", 55: "A",
    75: "B", 76: "B", 77: "B", 1005: "B",
    4: "C", 16: "C",
    0: "D", 1: "D",
    79: "E", 147: "E",
    160: "F",
}  # fmt: skip

# Per group: (count, Hermes cycles, Ibex cycles), summed by hand from
# fixture/results.json (h_cyc, i_cyc per statement):
#   A: 54 12199649 + 55 12499469; Ibex 728672 + -32990
#   B: 75 2076850 + 76 2578269 + 77 1231219 + 1005 1419097;
#      Ibex 801037 + 976853 + 483993 + 451018
#   C: 4 2046387 + 16 112947; Ibex 2346116 + 31144
#   D: 0 126359 + 1 473201; Ibex 103480 + 375301
#   E: 79 153209 + 147 52208; Ibex 162892 + 65989
#   F: 160 17486; Ibex 16691
EXPECTED_SUMS = {
    "A": (2, 24699118, 695682),
    "B": (4, 7305435, 2712901),
    "C": (2, 2159334, 2377260),
    "D": (2, 599560, 478781),
    "E": (2, 205417, 228881),
    "F": (1, 17486, 16691),
}
TOTAL = (13, 34986350, 6510196)

# Unresolved statements (cycle cost not above its spread) per group:
# (Hermes, Ibex), from the spreads in fixture/results.json: 160 for
# Hermes (17486 <= 20000), 55 for Ibex (-32990), 16 for Ibex (31144 is
# not above 31144).
EXPECTED_UNRESOLVED = {
    "A": (0, 1), "B": (0, 0), "C": (0, 1), "D": (0, 0), "E": (0, 0),
    "F": (1, 0), "total": (1, 2),
}


def load(name):
    with open(os.path.join(FIXTURE, name)) as f:
        return json.load(f)


class ClassifyTest(unittest.TestCase):
    def test_fixture_statements(self):
        prof = load("profile.json")
        for st in load("stmts.json"):
            self.assertEqual(
                groups.classify(st, prof[str(st["id"])]),
                EXPECTED_GROUP[st["id"]],
                st["stmt"],
            )

    def test_unmatched_statement_raises(self):
        with self.assertRaises(ValueError):
            groups.classify({"id": 9, "stmt": "sum += foo(x);"}, {})


    def test_profile_error_raises_naming_statement(self):
        with self.assertRaises(ValueError) as c:
            groups.classify({"id": 9, "stmt": "x.replace(a, b);"},
                            {"error": "boom"})
        self.assertIn("statement 9", str(c.exception))


class GroupsTest(unittest.TestCase):
    def rows(self, directory):
        out = subprocess.run(
            [sys.executable, os.path.join(HERE, "groups.py"),
             "--dir", directory],
            capture_output=True, text=True, check=True,
        ).stdout  # fmt: skip
        rows = {}
        for line in out.splitlines()[1:]:
            f = line.split()
            rows[f[0]] = f[1:]
        return rows

    def test_fixture_table(self):
        rows = self.rows(FIXTURE)
        self.assertEqual(sorted(rows), sorted(list(EXPECTED_SUMS) + ["total"]))
        for g, (n, h, i) in list(EXPECTED_SUMS.items()) + [("total", TOTAL)]:
            f = rows[g]
            self.assertEqual(int(f[0]), n, g)
            self.assertEqual(f[1], "%.2f" % (h / 1e6), g)
            self.assertEqual(f[2], "%.2f" % (i / 1e6), g)
            self.assertEqual(f[3], "%.2f" % (h / i), g)
            self.assertEqual((int(f[4]), int(f[5])), EXPECTED_UNRESOLVED[g], g)

    def test_hermes_only_has_no_ibex_columns(self):
        with tempfile.TemporaryDirectory() as d:
            for name in ("stmts.json", "profile.json"):
                shutil.copy(os.path.join(FIXTURE, name), d)
            res = load("results.json")
            for x in res["stmts"]:
                del x["i_cyc"], x["i_ins"]
            with open(os.path.join(d, "results.json"), "w") as f:
                json.dump(res, f)
            rows = self.rows(d)
        self.assertEqual(rows["A"], ["2", "24.70", "0"])
        self.assertEqual(rows["F"], ["1", "0.02", "1"])


FAKE_HERMESC = """#!/bin/sh
# copies the last argument to the file after -out
out=""
prev=""
for a in "$@"; do
  if [ "$prev" = "-out" ]; then out="$a"; fi
  prev="$a"
  last="$a"
done
cp "$last" "$out"
"""

FAKE_HERMES = """#!/bin/sh
# prints OK 0 for the setup-only file, else $FAKE_VALUE. If $FAKE_COUNT
# names a file, every statement run appends a line to it, and the run
# after $FAKE_FAIL_AFTER lines exits 1.
for a in "$@"; do last="$a"; done
case "$(basename "$last")" in
  base*) echo "OK 0" ;;
  *)
    if [ -n "$FAKE_COUNT" ]; then
      n=$(wc -l < "$FAKE_COUNT")
      if [ "$n" -ge "$FAKE_FAIL_AFTER" ]; then exit 1; fi
      echo x >> "$FAKE_COUNT"
    fi
    echo "OK $FAKE_VALUE" ;;
esac
"""

MINI_OCTANE = """function RegExpBenchmark() {
  var s0 = "x";
  function run() { return 0; }
  this.run = run;
}
BenchmarkSuite.RunSuites({});
"""

FAKE_IBEX3C = """#!/bin/sh
# ibex3c JS --script -o OUT: copies JS to OUT
js="$1"
while [ $# -gt 0 ]; do if [ "$1" = "-o" ]; then out="$2"; fi; shift; done
cp "$js" "$out"
"""

FAKE_IBEX3 = """#!/bin/sh
for a in "$@"; do last="$a"; done
case "$(basename "$last")" in
  base*) echo "OK 0" ;;
  *) echo "OK ${FAKE_IBEX_VALUE:-$FAKE_VALUE}" ;;
esac
"""

K_LOOP = 3  # the one-loop checksum of the one statement
R = 7


class CostTest(unittest.TestCase):
    """cost() on literal numbers: (min run - min setup) / R and spread."""

    def test_values(self):
        sys.path.insert(0, HERE)
        import measure
        from sampler import Sample

        runs = [Sample(1100, 5000, ""), Sample(1000, 5600, "")]
        setups = [Sample(130, 500, ""), Sample(100, 450, "")]
        # instructions: (1000 - 100) / 10, (100 + 30) / 10 = 13
        self.assertEqual(measure.cost(runs, setups, 10, "instructions"),
                         (90.0, 13.0))  # fmt: skip
        # cycles: (5000 - 450) / 10, (600 + 50) / 10
        self.assertEqual(measure.cost(runs, setups, 10, "cycles"),
                         (455.0, 65.0))  # fmt: skip


STUB = (
    "globalThis.print = console.log;\n"
    "globalThis.BenchmarkSuite = {ResetRNG() {}, RunSuites() {}};\n"
)
GEN_SRC = """function RegExpBenchmark() {
  var s = ["abcab", "xyz", "aaa"];
  function run() { return 0; }
  this.run = run;
}
BenchmarkSuite.RunSuites({});
"""


@unittest.skipUnless(shutil.which("node"), "node not on PATH")
class GenCheckTest(unittest.TestCase):
    """Statements that do not add to sum are checked through __chk."""

    def output(self, stmt, R=2):
        text = STUB + gen.source(GEN_SRC, {"K": 3, "stmt": stmt}, R)
        r = subprocess.run(["node", "-e", text], capture_output=True,
                           text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.strip()

    def test_discarded_match_result_is_counted(self):
        # /a/g matches 2 + 0 + 3 = 5 times per loop; R = 2.
        self.assertEqual(self.output("s[i].match(/a/g);"), "OK 10")

    def test_a_different_result_changes_the_sum(self):
        self.assertEqual(self.output("s[i].match(/b/g);"), "OK 4")
        self.assertEqual(self.output("s[i].match(/q/g);"), "OK 0")

    def test_value_kinds(self):
        self.assertEqual(self.output("s[i].match(/b/);", 1), "OK 1")
        self.assertEqual(self.output("/a/.test(s[i]);", 1), "OK 2")
        self.assertEqual(self.output("s[i].search(/a/);", 1), "OK -1")
        self.assertEqual(self.output("s[i].replace(/a/g, '');", 1), "OK 6")

    def test_statements_with_sum_are_unchanged(self):
        self.assertEqual(gen.checked_body("sum += s[i].length;"),
                         "sum += s[i].length;")
        self.assertEqual(gen.checked_body("s[i].match(/a/g);"),
                         "sum += __chk(s[i].match(/a/g));")


@unittest.skipUnless(shutil.which("perf"), "perf not on PATH")
class MeasureTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = self.tmp.name
        self.bin = os.path.join(t, "bin")
        os.mkdir(self.bin)
        for name, text in (("hermes", FAKE_HERMES), ("hermesc", FAKE_HERMESC),
                           ("ibex3", FAKE_IBEX3), ("ibex3c", FAKE_IBEX3C)):
            p = os.path.join(self.bin, name)
            with open(p, "w") as f:
                f.write(text)
            os.chmod(p, os.stat(p).st_mode | stat.S_IXUSR)
        self.dir = os.path.join(t, "work")
        os.mkdir(self.dir)

        def dump(name, obj):
            with open(os.path.join(self.dir, name), "w") as f:
                json.dump(obj, f)

        with open(os.path.join(self.dir, "regexp.js"), "w") as f:
            f.write(MINI_OCTANE)
        dump("stmts.json", [{"id": 0, "block": 0, "loop": 0, "K": 2,
                             "stmt": "sum += 3;"}])  # fmt: skip
        dump("profile.json", {"0": {"calls": 1, "len": 1, "checksum": K_LOOP}})
        # pass1's output; R = round(TARGET / per_rep) is 7 for this value.
        sys.path.insert(0, HERE)
        import measure

        dump("pass1.json", {"base_ins": 1, "per_rep": {"0": measure.TARGET / R}})
        self.measure = measure

    def tearDown(self):
        self.tmp.cleanup()

    def run_measure(self, value, mode="pass2", ibex=False, **extra):
        env = dict(os.environ, FAKE_VALUE=str(value), **extra)
        return subprocess.run(
            [sys.executable, os.path.join(HERE, "measure.py"),
             "--dir", self.dir, "--hermes-bin", self.bin,
             "--rounds", "2", "--max-other-cores", "1000"]
            + (["--ibex-bin", self.bin] if ibex else []) + [mode],
            capture_output=True, text=True, env=env,
        )  # fmt: skip

    def test_choice_of_r(self):
        self.assertEqual(self.measure.choose_reps(self.measure.TARGET / R), R)

    def test_checksum_r_times_k_passes(self):
        r = self.run_measure(K_LOOP * R)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(os.path.join(self.dir, "results.json")) as f:
            res = json.load(f)["stmts"]
        self.assertEqual(len(res), 1)
        self.assertEqual(res[0]["R"], R)
        for k in ("h_cyc", "h_ins", "h_cyc_spread", "h_ins_spread"):
            self.assertIn(k, res[0])
        self.assertNotIn("i_cyc", res[0])

    def write_pass1(self, h, i=None):
        d = {"base_ins": 1, "per_rep": {"0": self.measure.TARGET / h}}
        if i is not None:
            d["per_rep_i"] = {"0": self.measure.TARGET / i}
        with open(os.path.join(self.dir, "pass1.json"), "w") as f:
            json.dump(d, f)

    def reps_of_results(self):
        with open(os.path.join(self.dir, "results.json")) as f:
            return json.load(f)["stmts"][0]["R"]

    def test_r_is_the_larger_choice_when_ibex_is_faster(self):
        self.write_pass1(7, 20)  # Ibex needs more repetitions
        r = self.run_measure(K_LOOP * 20, ibex=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.reps_of_results(), 20)

    def test_r_is_the_larger_choice_when_hermes_is_faster(self):
        self.write_pass1(30, 7)
        r = self.run_measure(K_LOOP * 30, ibex=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.reps_of_results(), 30)

    def test_hermes_only_ignores_ibex_calibration(self):
        self.write_pass1(7, 20)
        r = self.run_measure(K_LOOP * 7)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.reps_of_results(), 7)

    def test_ibex_pass2_needs_ibex_calibration(self):
        self.write_pass1(7)
        r = self.run_measure(K_LOOP * 7, ibex=True)
        self.assertEqual(r.returncode, 1)
        self.assertIn("Ibex calibration", r.stderr)

    def test_pass1_calibrates_both_engines(self):
        r = self.run_measure(K_LOOP * self.measure.PASS1_R, mode="pass1",
                             ibex=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        with open(os.path.join(self.dir, "pass1.json")) as f:
            p1 = json.load(f)
        self.assertEqual(list(p1["per_rep"]), ["0"])
        self.assertEqual(list(p1["per_rep_i"]), ["0"])

    def test_results_written_after_each_round(self):
        # Statement runs: 1 in round 1, the 2nd one fails (round 2).
        count = os.path.join(self.dir, "count")
        open(count, "w").close()
        r = self.run_measure(K_LOOP * R, FAKE_COUNT=count, FAKE_FAIL_AFTER="1")
        self.assertEqual(r.returncode, 1)
        with open(os.path.join(self.dir, "results.json")) as f:
            res = json.load(f)["stmts"]
        self.assertEqual(len(res), 1)

    def test_pass2_refuses_incomplete_pass1(self):
        with open(os.path.join(self.dir, "pass1.json"), "w") as f:
            json.dump({"base_ins": 1, "per_rep": {}}, f)
        r = self.run_measure(K_LOOP * R)
        self.assertEqual(r.returncode, 1)
        self.assertIn("pass1", r.stderr)

    def test_missing_perf_is_a_clear_error(self):
        r = subprocess.run(
            [sys.executable, os.path.join(HERE, "measure.py"),
             "--dir", self.dir, "--hermes-bin", self.bin, "pass2"],
            capture_output=True, text=True, env=dict(os.environ, PATH=self.bin),
        )  # fmt: skip
        self.assertEqual(r.returncode, 1)
        self.assertIn("perf not found", r.stderr)
        self.assertNotIn("Traceback", r.stderr)

    def test_wrong_checksum_fails_naming_statement(self):
        r = self.run_measure(K_LOOP)  # one loop's sum, not R loops'
        self.assertEqual(r.returncode, 1)
        self.assertIn("statement 0", r.stderr)
        self.assertIn("hermes", r.stderr)


if __name__ == "__main__":
    unittest.main()
