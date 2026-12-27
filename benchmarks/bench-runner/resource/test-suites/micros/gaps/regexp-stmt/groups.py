#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# This source code is licensed under the MIT license found in the
# LICENSE file in the root directory of this source tree.

"""Print the Octane RegExp per-statement results by group A-F.

groups.py --dir DIR reads DIR/stmts.json, profile.json and results.json
and prints, per group and in total, the statement count, Hermes and Ibex
megacycles (the sum of the per-loop cycle costs), H/I, and per engine
the number of unresolved statements: those whose cycle cost is not above
their spread (a negative cost counts). Unresolved costs are still
summed, so a group with unresolved statements has a noisy total.
classify() is the group rule of dz 01a26bb9-4981."""

import argparse
import json
import os
import sys

GROUPS = "ABCDEF"


def classify(stmt, prof):
    """Return the group letter of a statement, given its Node profile.

    """
    if "error" in prof:
        raise ValueError(
            "statement %s: profile has an error: %s"
            % (stmt.get("id"), prof["error"])
        )
    text = stmt["stmt"]
    if ".replace(" in text:
        if "re17" in text:
            return "A"
        calls = prof.get("calls", 0)
        if calls and prof["len"] / calls > 1000:
            return "B"
        return "C"
    if "Exec(" in text or ".exec(" in text:
        return "D"
    if ".split(" in text:
        return "E"
    if any(k in text for k in (".match(", ".test(", ".search(")):
        return "F"
    raise ValueError("no group for statement %s: %s" % (stmt.get("id"), text))


def load_json(directory, name):
    with open(os.path.join(directory, name)) as f:
        return json.load(f)


def unresolved(x, engine):
    """True if the engine's cycle cost is not above its spread."""
    return x[engine + "_cyc"] <= x[engine + "_cyc_spread"]


def table(directory):
    """Return {group or 'total': [count, hermes_cyc, ibex_cyc or None,
    hermes_unresolved, ibex_unresolved or None]}."""
    stmts = load_json(directory, "stmts.json")
    prof = load_json(directory, "profile.json")
    res = {x["id"]: x for x in load_json(directory, "results.json")["stmts"]}
    rows = {g: [0, 0.0, 0.0, 0, 0] for g in GROUPS}
    have_ibex = all("i_cyc" in x for x in res.values())
    for st in stmts:
        x = res[st["id"]]
        row = rows[classify(st, prof[str(st["id"])])]
        row[0] += 1
        row[1] += x["h_cyc"]
        row[2] += x.get("i_cyc", 0)
        row[3] += unresolved(x, "h")
        row[4] += have_ibex and unresolved(x, "i")
    rows["total"] = [sum(rows[g][i] for g in GROUPS) for i in range(5)]
    for r in rows.values():
        if not have_ibex:
            r[2] = r[4] = None
    return rows


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dir", required=True, help="working directory")
    args = ap.parse_args()
    rows = table(args.dir)
    have_ibex = rows["total"][2] is not None
    head = "%-6s %5s %9s" % ("group", "count", "Hermes")
    head += " %9s %7s" % ("Ibex", "H/I") if have_ibex else ""
    head += " %7s" % "unresH"
    head += " %7s" % "unresI" if have_ibex else ""
    print(head + "   (Mcyc; unres = cost not above spread)")
    for g, (n, h, i, uh, ui) in rows.items():
        line = "%-6s %5d %9.2f" % (g, n, h / 1e6)
        if have_ibex:
            ratio = "%7.2f" % (h / i) if i else "%7s" % "-"
            line += " %9.2f %s" % (i / 1e6, ratio)
        line += " %7d" % uh
        line += " %7d" % ui if have_ibex else ""
        print(line)


if __name__ == "__main__":
    sys.exit(main())
