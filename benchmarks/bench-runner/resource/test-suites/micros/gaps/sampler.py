# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Quiet-machine gated `perf stat` sampling shared by the gap drivers."""

import os
import re
import resource
import shutil
import subprocess
import sys
import time
from collections import namedtuple

Sample = namedtuple("Sample", ["instructions", "cycles", "stdout"])

# Busy-machine retries at retry_wait_s (2 s) each: 30 minutes, long
# enough to wait out another session's build.
DEFAULT_MAX_RETRIES = 900


class SampleError(Exception):
    """A sample could not be taken or the measured command failed."""


def require_perf():
    """Raise SampleError unless the perf binary is on PATH."""
    if not shutil.which("perf"):
        raise SampleError(
            "perf not found on PATH (install linux-tools / perf)"
        )


def read_proc_stat():
    """Return (busy, total) jiffies from the aggregate cpu line."""
    with open("/proc/stat") as f:
        line = f.readline()
    if not line.startswith("cpu "):
        raise SampleError("unexpected /proc/stat first line: " + line)
    v = [int(x) for x in line.split()[1:]]
    busy = v[0] + v[1] + v[2] + v[5] + v[6] + v[7]
    return busy, busy + v[3] + v[4]


def other_cores(busy_delta_jiffies, own_cpu_s, wall_s, clk_tck):
    """Average number of cores busy with work other than our own."""
    return max(0, (busy_delta_jiffies / clk_tck - own_cpu_s) / wall_s)


def _default_runner(cmd):
    """Run cmd; return (returncode, stdout, stderr, children_cpu_seconds)."""
    r0 = resource.getrusage(resource.RUSAGE_CHILDREN)
    try:
        p = subprocess.run(
            cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True
        )
    except FileNotFoundError as e:
        raise SampleError("cannot run %s: %s" % (cmd[0], e.strerror))
    r1 = resource.getrusage(resource.RUSAGE_CHILDREN)
    cpu = (r1.ru_utime - r0.ru_utime) + (r1.ru_stime - r0.ru_stime)
    return p.returncode, p.stdout, p.stderr, cpu


_CSV = re.compile(r"^\s*([^,]*),[^,]*,(instructions|cycles)(?::\w+)?,")


class Sampler:
    """Runs commands under perf stat, only while the machine is quiet."""

    def __init__(
        self,
        max_other_cores=1.6,
        retry_wait_s=2.0,
        max_retries=DEFAULT_MAX_RETRIES,
        clock=time.monotonic,
        stat_reader=read_proc_stat,
        runner=_default_runner,
        clk_tck=None,
        sleep=time.sleep,
    ):
        self.max_other_cores = max_other_cores
        self.retry_wait_s = retry_wait_s
        self.max_retries = max_retries
        self.clock = clock
        self.stat_reader = stat_reader
        self.runner = runner
        self.clk_tck = clk_tck or os.sysconf("SC_CLK_TCK")
        self.sleep = sleep

    def sample(self, cmd, label=None, check=None):
        """Run cmd under perf stat and return its Sample.

        check, if given, is called with the stdout of every run, kept or
        discarded as busy, and returns None or a message; a message makes
        the sample fail with SampleError (a busy run's wrong output is
        never ignored).
        """
        label = label or " ".join(cmd)
        perf = ["perf", "stat", "-x,", "-e", "instructions,cycles"] + list(cmd)
        for _ in range(self.max_retries):
            busy0, _ = self.stat_reader()
            w0 = self.clock()
            rc, out, err, own = self.runner(perf)
            w1 = self.clock()
            busy1, _ = self.stat_reader()
            if rc != 0:
                raise SampleError(
                    "%s: exit %d\n%s" % (label, rc, (err + out).strip())
                )
            if check is not None:
                bad = check(out)
                if bad:
                    raise SampleError("%s: %s" % (label, bad))
            counts = {}
            for line in err.splitlines():
                if not line.strip():
                    continue
                m = _CSV.match(line)
                if not m:
                    raise SampleError("%s: stderr: %s" % (label, err.strip()))
                try:
                    counts[m.group(2)] = int(m.group(1))
                except ValueError:
                    raise SampleError("%s: perf: %s" % (label, line.strip()))
            if "instructions" not in counts or "cycles" not in counts:
                raise SampleError("%s: perf gave no counts" % label)
            other = other_cores(
                busy1 - busy0, own, max(w1 - w0, 1e-9), self.clk_tck
            )
            if other > self.max_other_cores:
                print("retry %s other=%.2f" % (label, other), file=sys.stderr)
                self.sleep(self.retry_wait_s)
                continue
            return Sample(counts["instructions"], counts["cycles"], out)
        raise SampleError(
            "%s: machine stayed busy for %d samples" % (label, self.max_retries)
        )
