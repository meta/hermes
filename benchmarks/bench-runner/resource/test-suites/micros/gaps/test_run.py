# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Tests for sampler.py and run.py (unittest)."""

import contextlib
import io
import os
import subprocess
import sys
import tempfile
import unittest

import run
import sampler
from sampler import Sample, SampleError, Sampler, other_cores

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.environ.get("HERMES_GAPS_BUILD")
BUILD = os.path.abspath(BUILD) if BUILD else None
needs_build = unittest.skipUnless(BUILD, "HERMES_GAPS_BUILD not set")


def S(ins, cyc=None):
    return Sample(ins, ins if cyc is None else cyc, "")


class MakeCopyTest(unittest.TestCase):
    SRC = "a\n  const N = 1000; // ITERATIONS\nb\n"

    def test_only_the_number_changes(self):
        c = run.make_copy(self.SRC, 3)
        a, b = self.SRC.splitlines(), c.splitlines()
        self.assertEqual(len(a), len(b))
        diff = [i for i in range(len(a)) if a[i] != b[i]]
        self.assertEqual(diff, [1])
        self.assertEqual(b[1], "  const N = 3000; // ITERATIONS")

    def test_marker_count(self):
        with self.assertRaises(ValueError):
            run.make_copy("const N = 1;\n", 2)
        with self.assertRaises(ValueError):
            run.make_copy(self.SRC + self.SRC, 2)


class CellStatsTest(unittest.TestCase):
    def test_slope_is_difference_of_minima(self):
        r = run.cell_stats(
            {1: [S(100), S(150)], 2: [S(200), S(210)], 3: [S(300)]}, 1
        )
        self.assertEqual(r["ins"], 100)
        self.assertEqual(r["ins_spread"], 60)
        self.assertFalse(r["nonlinear"])

    def test_nonlinear(self):
        r = run.cell_stats(
            {1: [S(100), S(150)], 2: [S(200), S(210)], 3: [S(330)]}, 1
        )
        self.assertTrue(r["nonlinear"])

    def test_cycles_nonlinear_only_is_reported(self):
        r = run.cell_stats(
            {1: [S(100, 100)], 2: [S(200, 200)], 3: [S(300, 400)]}, 1
        )
        self.assertFalse(r["nonlinear"])
        self.assertTrue(r["cyc_nonlinear"])

    def test_instructions_nonlinear_only(self):
        r = run.cell_stats(
            {1: [S(100, 100)], 2: [S(200, 200)], 3: [S(400, 300)]}, 1
        )
        self.assertTrue(r["nonlinear"])
        self.assertFalse(r["cyc_nonlinear"])

    def test_bad_marker_forms(self):
        for bad in ("const N = 1e6; // ITERATIONS\n",
                    "const N = 1_000; // ITERATIONS\n"):
            with self.assertRaises(ValueError):
                run.make_copy(bad, 2)

    def test_divides_by_n(self):
        r = run.cell_stats({1: [S(1000)], 2: [S(3000)], 3: [S(5000)]}, 10)
        self.assertEqual(r["ins"], 200)


class OtherCoresTest(unittest.TestCase):
    def test_values(self):
        self.assertEqual(other_cores(300, 1.0, 2.0, 100), 1.0)
        self.assertEqual(other_cores(100, 1.0, 1.0, 100), 0.0)
        self.assertEqual(other_cores(0, 5.0, 1.0, 100), 0.0)


PERF_OK = "1000,,instructions,1,100.00,,\n2000,,cycles,1,100.00,,\n"


class FakeMachine:
    """Reports `busy_cores` other cores for the first `noisy` samples."""

    def __init__(self, noisy):
        self.noisy = noisy
        self.t = 0.0
        self.busy = 0
        self.samples = 0

    def clock(self):
        return self.t

    def stat(self):
        return self.busy, self.busy

    def runner(self, cmd):
        self.samples += 1
        self.t += 1.0
        if self.samples <= self.noisy:
            self.busy += 400  # 4 cores for 1s at 100 jiffies/s
        return 0, "out%d" % self.samples, PERF_OK, 0.0

    def sampler(self, **kw):
        return Sampler(
            clock=self.clock,
            stat_reader=self.stat,
            runner=self.runner,
            clk_tck=100,
            sleep=lambda s: None,
            **kw
        )


class SamplerTest(unittest.TestCase):
    def test_retries_until_quiet(self):
        m = FakeMachine(noisy=2)
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            s = m.sampler().sample(["x"], label="lab")
        self.assertEqual(s, Sample(1000, 2000, "out3"))
        lines = err.getvalue().splitlines()
        self.assertEqual(len(lines), 2)
        self.assertTrue(all(l.startswith("retry lab other=4.00") for l in lines))

    def test_gives_up(self):
        m = FakeMachine(noisy=100)
        with contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaises(SampleError):
                m.sampler(max_retries=3).sample(["x"])
        self.assertEqual(m.samples, 3)

    def test_check_sees_discarded_busy_run(self):
        # Wrong output while busy, right output once quiet: the busy
        # run is discarded for its load but its output is still checked.
        m = FakeMachine(noisy=1)
        m.runner = (lambda orig: lambda cmd: (
            lambda r: (r[0], "wrong" if m.samples == 1 else "right",
                       r[2], r[3]))(orig(cmd)))(m.runner)

        def check(out):
            return None if out == "right" else "bad output %r" % out

        with contextlib.redirect_stderr(io.StringIO()):
            with self.assertRaisesRegex(SampleError, "bad output 'wrong'"):
                m.sampler().sample(["x"], label="lab", check=check)
        self.assertEqual(m.samples, 1)

    def test_check_passes_when_every_run_is_right(self):
        m = FakeMachine(noisy=2)
        seen = []

        def check(out):
            seen.append(out)
            return None

        with contextlib.redirect_stderr(io.StringIO()):
            s = m.sampler().sample(["x"], check=check)
        self.assertEqual(seen, ["out1", "out2", "out3"])
        self.assertEqual(s.stdout, "out3")

    def test_nonzero_exit(self):
        m = FakeMachine(0)
        m.runner = lambda cmd: (1, "", "boom text\n", 0.0)
        with self.assertRaises(SampleError) as c:
            m.sampler().sample(["x"])
        self.assertIn("boom text", str(c.exception))

    def test_nonzero_exit_with_counts(self):
        m = FakeMachine(0)
        m.runner = lambda cmd: (1, "", PERF_OK, 0.0)
        with self.assertRaises(SampleError):
            m.sampler().sample(["x"])

    def test_unexpected_stderr(self):
        m = FakeMachine(0)
        m.runner = lambda cmd: (0, "", "warning!\n" + PERF_OK, 0.0)
        with self.assertRaises(SampleError):
            m.sampler().sample(["x"])


MICRO = """
if (typeof print === "undefined") globalThis.print = console.log;
// EXPECT-LOOP-OPS: %s
function kernel(n, o) {
  "noinline";
  var s = 0;
%s
}
function main() {
  const N = 100; // ITERATIONS
  print("t: " + kernel(N, {x: 1}));
}
main();
"""

BODY_IN_LOOP = """  for (var i = 0; i < n; i++) { s += o.x; }
  return s;"""
BODY_HOISTED = """  var v = o.x;
  for (var i = 0; i < n; i++) { s += v; }
  return s;"""
BODY_NESTED = """  for (var i = 0; i < n; i++) {
    s += o.x;
    for (var k = 0; k < 3; k++) { s += k; }
  }
  return s;"""


@needs_build
class CheckOpsTest(unittest.TestCase):
    def check(self, expect, body):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "m.js")
            with open(p, "w") as f:
                f.write(MICRO % (expect, body))
            return run.check_ops(BUILD, p)

    def test_present(self):
        self.assertEqual(self.check('GetById:"x"', BODY_IN_LOOP), [])

    def test_wrong_operand(self):
        self.assertEqual(
            self.check('GetById:"y"', BODY_IN_LOOP), ['GetById:"y"']
        )

    def test_absent_op(self):
        self.assertEqual(self.check("Call", BODY_IN_LOOP), ["Call"])

    def test_add_does_not_match_addn(self):
        # Only the counter's AddN is in the loop; `Add` must not match it.
        body = """  for (var i = 0; i < n; i++) { s = o.x; }
  return s;"""
        self.assertEqual(self.check("Add", body), ["Add"])
        self.assertEqual(self.check("AddN", body), [])

    def test_short_form_matches(self):
        # `x` has a small cache index: GetByIdShort.
        self.assertEqual(self.check("GetById", BODY_IN_LOOP), [])

    def test_hoisted(self):
        self.assertEqual(
            self.check('GetById:"x"', BODY_HOISTED), ['GetById:"x"']
        )

    def test_outer_loop_only(self):
        self.assertEqual(
            self.check('GetById:"x"', BODY_NESTED), ['GetById:"x"']
        )


class OpMatchesTest(unittest.TestCase):
    def test_exact_short_and_long(self):
        for op in ("GetById", "GetByIdShort", "GetByIdLong"):
            self.assertTrue(run.op_matches("GetById", op), op)

    def test_not_a_prefix_match(self):
        self.assertFalse(run.op_matches("Add", "AddN"))
        self.assertFalse(run.op_matches("Call", "CallBuiltin"))
        self.assertFalse(run.op_matches("GetById", "GetByIdWithReceiver"))
        self.assertFalse(run.op_matches("Call", "Call2"))


@needs_build
class RunTest(unittest.TestCase):
    def test_throwing_micro(self):
        src = (MICRO % ('GetById:"x"', BODY_IN_LOOP)).replace(
            'print("t: "', 'throw new Error("micro-boom-text"); print("t: "'
        )
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "m.js")
            with open(p, "w") as f:
                f.write(src)
            r = subprocess.run(
                [sys.executable, os.path.join(HERE, "run.py"),
                 "--build", BUILD, "--mode", "interp", "--rounds", "1", p],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            )
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("micro-boom-text", r.stderr)


@needs_build
class BadMarkerTest(unittest.TestCase):
    def test_bad_marker_fails_only_that_micro(self):
        good = (MICRO % ('GetById:"x"', BODY_IN_LOOP)).replace(
            "N = 100;", "N = 500000;")
        bad = good + "\nconst M = 5; // ITERATIONS\n"
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name, src in (("a.js", good), ("b.js", bad), ("c.js", good)):
                p = os.path.join(d, name)
                with open(p, "w") as f:
                    f.write(src)
                paths.append(p)
            r = subprocess.run(
                [sys.executable, os.path.join(HERE, "run.py"),
                 "--build", BUILD, "--mode", "interp", "--rounds", "1"]
                + paths,
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
            )
        self.assertEqual(r.returncode, 1)
        self.assertIn("FAIL", r.stderr)
        self.assertIn("a.js", r.stdout, r.stderr)
        self.assertIn("c.js", r.stdout)
        self.assertNotIn("b.js", r.stdout)
        self.assertNotIn("Traceback", r.stderr)


@needs_build
class SameFileNameTest(unittest.TestCase):
    def test_each_micro_compiles_its_own_source(self):
        # run_micro tags copies by file name and build index, so a/m.js and
        # b/m.js in one run share a tag and a temp directory.
        with tempfile.TemporaryDirectory() as tmp:
            for value in ("1", "2"):
                prep = run.Prepared(BUILD, "m.js", "print(%s);\n" % value,
                                    tmp, "m.js-0")
                out = subprocess.run(
                    prep.command("interp", 0),
                    stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                ).stdout
                self.assertEqual(out, value + "\n")


class MicroKindTest(unittest.TestCase):
    def test_whole_run_file_is_whole(self):
        self.assertEqual(
            run.micro_kind("// WHOLE-RUN\nprint(1);\n"), "whole")

    def test_no_kernel_and_no_whole_run_line_fails(self):
        # e.g. `function kernal(`: a typo must not become a boot run.
        with self.assertRaisesRegex(run.MicroError, "WHOLE-RUN"):
            run.micro_kind("print(1);\n")
        src = (MICRO % ('GetById:"x"', BODY_IN_LOOP)).replace(
            "function kernel", "function kernal").replace(
            "// ITERATIONS", "")
        with self.assertRaisesRegex(run.MicroError, "WHOLE-RUN"):
            run.micro_kind(src)

    def test_kernel_and_whole_run_line_fails(self):
        src = "// WHOLE-RUN\n" + (MICRO % ('GetById:"x"', BODY_IN_LOOP))
        with self.assertRaisesRegex(run.MicroError, "WHOLE-RUN"):
            run.micro_kind(src)

    def test_full_micro_is_marked(self):
        self.assertEqual(
            run.micro_kind(MICRO % ('GetById:"x"', BODY_IN_LOOP)), "marked")

    def test_kernel_without_ops_line_fails(self):
        src = "".join(
            l + "\n" for l in (MICRO % ("X", BODY_IN_LOOP)).splitlines()
            if "EXPECT-LOOP-OPS" not in l)
        with self.assertRaisesRegex(run.MicroError, "EXPECT-LOOP-OPS"):
            run.micro_kind(src)

    def test_empty_ops_line_fails(self):
        with self.assertRaisesRegex(run.MicroError, "EXPECT-LOOP-OPS"):
            run.micro_kind(MICRO % ("", BODY_IN_LOOP))

    def test_kernel_without_marker_fails(self):
        src = (MICRO % ('GetById:"x"', BODY_IN_LOOP)).replace(
            "// ITERATIONS", "")
        with self.assertRaisesRegex(run.MicroError, "marker"):
            run.micro_kind(src)

    def test_marker_without_kernel_fails(self):
        with self.assertRaisesRegex(run.MicroError, "no kernel"):
            run.micro_kind("const N = 5; // ITERATIONS\n")


@needs_build
class MissingPartsTest(unittest.TestCase):
    def run_driver(self, src, *extra, env=None):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "m.js")
            with open(p, "w") as f:
                f.write(src)
            return subprocess.run(
                [sys.executable, os.path.join(HERE, "run.py"),
                 "--build", BUILD, "--mode", "interp", "--rounds", "1",
                 *extra, p],
                stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                env=env,
            )

    def test_check_ops_only_fails_without_ops_line(self):
        src = "".join(
            l + "\n" for l in (MICRO % ("X", BODY_IN_LOOP)).splitlines()
            if "EXPECT-LOOP-OPS" not in l)
        r = self.run_driver(src, "--check-ops-only")
        self.assertEqual(r.returncode, 1)
        self.assertIn("EXPECT-LOOP-OPS", r.stderr)

    def test_measuring_fails_without_marker(self):
        src = (MICRO % ('GetById:"x"', BODY_IN_LOOP)).replace(
            "// ITERATIONS", "")
        r = self.run_driver(src)
        self.assertEqual(r.returncode, 1)
        self.assertIn("marker", r.stderr)
        self.assertEqual(r.stdout.count("m.js"), 0)

    def test_whole_run_file_passes_check_ops_only(self):
        r = self.run_driver("// WHOLE-RUN\nprint(1);\n", "--check-ops-only")
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_file_without_kernel_or_whole_run_fails(self):
        r = self.run_driver("print(1);\n", "--check-ops-only")
        self.assertEqual(r.returncode, 1)
        self.assertIn("WHOLE-RUN", r.stderr)

    def test_missing_perf_is_a_clear_error(self):
        with tempfile.TemporaryDirectory() as empty:
            r = self.run_driver(MICRO % ('GetById:"x"', BODY_IN_LOOP),
                                env=dict(os.environ, PATH=empty))
        self.assertEqual(r.returncode, 1)
        self.assertIn("perf not found", r.stderr)
        self.assertNotIn("Traceback", r.stderr)

    def test_max_retries_is_an_option(self):
        r = self.run_driver(
            "// WHOLE-RUN\n", "--check-ops-only", "--max-retries", "7")
        self.assertEqual(r.returncode, 0, r.stderr)


class RotationTest(unittest.TestCase):
    """The order in which builds are sampled, per round."""

    class Prep:
        def __init__(self, build, micro):
            self.build, self.micro = build, micro

        def command(self, mode, mult):
            return [self.build, mode, str(mult)]

    class Recorder:
        def __init__(self):
            self.order = []

        def sample(self, cmd, label=None, check=None):
            self.order.append(cmd[0])
            return S(100)

    def preps(self):
        return {b: self.Prep(b, "m.js") for b in ("A", "B")}

    def test_whole_run_cells_rotate_across_builds(self):
        rec = self.Recorder()
        cells = [("A", "interp"), ("B", "interp")]
        run.measure_whole(self.preps(), cells, rec, 4)
        # round r starts at builds[r % 2]
        self.assertEqual(rec.order, ["B", "A", "A", "B", "B", "A", "A", "B"])

    def test_marked_cells_rotate_across_builds(self):
        rec = self.Recorder()
        cells = [("A", "interp"), ("B", "interp")]
        run.measure(self.preps(), cells, rec, 2, 1, 10)
        self.assertEqual(rec.order, ["B"] * 3 + ["A"] * 3 + ["A"] * 3 + ["B"] * 3)


class EmptyCellsTest(unittest.TestCase):
    def test_native_mode_over_whole_run_file_is_skipped(self):
        class Boom:
            def sample(self, *a, **k):
                raise AssertionError("must not sample")

        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "boot.js")
            with open(p, "w") as f:
                f.write("// WHOLE-RUN\n")
            self.assertEqual(
                run.run_micro(p, ["B"], ["native"], 2, Boom(), d), {})

    def test_empty_cells_do_not_divide_by_zero(self):
        self.assertEqual(run.measure_whole({}, [], None, 3), {})
        self.assertEqual(run.rotated([], 1), [])


class MicroCheckTest(unittest.TestCase):
    def test_result_line_required(self):
        c = run._micro_check("/x/alloc-foo.js")
        self.assertIsNone(c("alloc-foo: 123\n"))
        self.assertIsNotNone(c(""))
        self.assertIsNotNone(c("alloc-foo: NaN\n"))


class RetriesTest(unittest.TestCase):
    def test_default_waits_out_a_long_build(self):
        # 900 retries at 2 s each is 30 minutes.
        self.assertGreaterEqual(
            Sampler().max_retries * Sampler().retry_wait_s, 1800)
        self.assertEqual(sampler.DEFAULT_MAX_RETRIES, Sampler().max_retries)


if __name__ == "__main__":
    unittest.main()
