#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Profile every Octane RegExp statement in Node.

profile_node.py --dir DIR runs each statement's loop once in Node with
RegExp.prototype.exec instrumented and writes DIR/profile.json:
{id: {calls, matched, len, nonascii, res, checksum}} where checksum is
the statement's one-loop "OK <sum>" value, the expected output of every
engine (measure.py multiplies it by R). calls, matched and len count the
exec calls, how many found a match and the subject lengths; nonascii
counts non-ASCII subjects.

Instrumenting `exec` is observable, so this run is only for
classification and checksums, never for timing. String.prototype.replace,
split and match with a RegExp argument reach RegExp.prototype[@@replace]
etc., which call RegExpExec, which calls the (patched) `exec` property,
so those calls are counted too."""

import argparse
import json
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen  # noqa: E402

PRE = r"""
globalThis.print = (...a) => console.log(...a);
const __orig = RegExp.prototype.exec;
const __st = { calls: 0, matched: 0, len: 0, nonascii: 0, res: {} };
RegExp.prototype.exec = function (s) {
  if (globalThis.__on) {
    const str = String(s);
    __st.calls++; __st.len += str.length;
    for (let j = 0; j < str.length; j++)
      if (str.charCodeAt(j) > 127) { __st.nonascii++; break; }
    const k = "/" + this.source + "/" + this.flags;
    __st.res[k] = (__st.res[k] || 0) + 1;
    globalThis.__on = false;
    const r = __orig.call(this, s);
    globalThis.__on = true;
    if (r !== null) __st.matched++;
    return r;
  }
  return __orig.call(this, s);
};
"""

PRINT = "print('OK ' + B.one());"
INSTRUMENTED = (
    "globalThis.__on = true; var __r = B.one(); globalThis.__on = false;\n"
    "__st.checksum = __r;\nconsole.log(JSON.stringify(__st));"
)


def profile_one(job):
    directory, src, st = job
    body = gen.source(src, st, 1)
    if PRINT not in body:
        raise ValueError("generated source has no %r" % PRINT)
    js = os.path.join(directory, "f", "node_%d.js" % st["id"])
    with open(js, "w") as f:
        f.write(PRE + body.replace(PRINT, INSTRUMENTED))
    r = subprocess.run(["node", js], capture_output=True, text=True)
    os.remove(js)
    try:
        return st["id"], json.loads(r.stdout.strip().splitlines()[-1])
    except Exception:
        return st["id"], {"error": (r.stdout + r.stderr)[-300:]}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dir", required=True, help="directory of gen.py")
    ap.add_argument("--jobs", type=int, default=8)
    args = ap.parse_args()
    os.makedirs(os.path.join(args.dir, "f"), exist_ok=True)
    src, stmts = gen.load(args.dir)
    with ThreadPoolExecutor(args.jobs) as ex:
        prof = dict(ex.map(profile_one, [(args.dir, src, s) for s in stmts]))
    with open(os.path.join(args.dir, "profile.json"), "w") as f:
        json.dump({str(k): v for k, v in prof.items()}, f)
    errors = {k: v["error"] for k, v in prof.items() if "error" in v}
    print("profiled", len(prof), "errors", len(errors))
    for k, e in sorted(errors.items())[:5]:
        print("statement %d: %s" % (k, e), file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
