#!/usr/bin/env python3
"""Collects one CI run's measurements into a single metrics file (issue #14).

The build jobs write one JSON file per measurement (conformance, true-peak error,
true-peak gate, bench, aliasing) and the golden tests a JSON line per golden
comparison. This reads whichever of them are present and writes one document:

    {"schema": 1, "commit", "ref", "run_id", "date", "platform", "version",
     "missing": [files not found],
     "metrics": [{"id", "group", "value", "unit", "better", "limit", "noisy"}, ...]}

better is "lower", "higher" or "none"; limit is the gate's limit or null. noisy
marks timings, which vary from run to run on shared machines; the trend view
only flags large changes in those.

Standard library only, so it runs on every CI runner without installing anything.
"""

from __future__ import annotations

import argparse
import datetime as dt
import glob
import json
import math
import os
import sys
from pathlib import Path

SCHEMA = 1


def metric(id_, group, value, unit, better, limit=None, noisy=False):
    if value is not None and not math.isfinite(value):
        value = None
    return {"id": id_, "group": group, "value": value, "unit": unit, "better": better,
            "limit": limit, "noisy": noisy}


def from_conformance(doc):
    failed = sum(1 for r in doc["results"] if not r["pass"])
    used = 0.0
    for r in doc["results"]:
        for c in r["checks"]:
            err = c["measured"] - c["expected"]
            tol = c["tolerance_above"] if err >= 0 else c["tolerance_below"]
            used = max(used, abs(err) / tol if tol > 0 else (math.inf if err else 0.0))
    rate = int(doc["sample_rate"])
    return [
        metric(f"conformance.{rate}.cases_failed", "Loudness conformance", failed, "cases", "lower", 0),
        metric(f"conformance.{rate}.tolerance_used", "Loudness conformance", used, "share of tolerance",
               "lower", 1.0),
    ]


def from_truepeak_error(doc):
    rate = int(doc["sample_rate"])
    return [
        metric(f"truepeak_error.{rate}.worst_under_read", "True-peak meter error", doc["band_worst_under_read_db"],
               "dB", "higher", -doc["published_max_under_read_db"]),
        metric(f"truepeak_error.{rate}.worst_over_read", "True-peak meter error", doc["band_worst_over_read_db"],
               "dB", "lower"),
    ]


def from_truepeak_gate(doc):
    rows = doc["rows"]

    def worst(key):
        values = [r[key] for r in rows if r.get(key) is not None]
        return max(values) if values else None

    return [
        metric("truepeak_gate.worst_output", "True-peak gate", worst("output_dbtp"), "dBTP", "lower",
               doc["ceiling_dbtp"]),
        metric("truepeak_gate.signals_over", "True-peak gate", sum(1 for r in rows if not r["holds"]), "signals",
               "lower", 0),
        metric("truepeak_gate.worst_aac_256", "True-peak gate", worst("aac_256_dbtp"), "dBTP", "lower"),
        metric("truepeak_gate.worst_vorbis_320", "True-peak gate", worst("vorbis_320_dbtp"), "dBTP", "lower"),
    ]


def from_bench(doc):
    out = []
    for row in doc["cpu_percent"]:
        out.append(metric(f"bench.cpu.{row['chain']}.{row['rate']}", "Load", row["percent"], "% of a core", "lower",
                          noisy=True))
    full48 = [r["percent"] for r in doc["cpu_percent"] if r["chain"] == "full" and r["rate"] == 48000]
    if full48 and full48[0] > 0:
        out.append(metric("bench.render_speed.full.48000", "Load", 100.0 / full48[0], "x real time", "higher",
                          noisy=True))
    cb = doc["callback_ms"]
    out.append(metric("bench.callback.p999", "Callback time", cb["p999"], "ms", "lower", noisy=True))
    out.append(metric("bench.callback.worst", "Callback time", cb["worst"], "ms", "lower", noisy=True))
    # The linear-phase engines (#92), each at 44.1 and 48 kHz; older files have none.
    for row in doc.get("linear_callback_ms", []):
        out.append(metric(f"bench.callback.{row['engine']}.{int(row['rate'])}.worst", "Callback time", row["worst"], "ms",
                          "lower", noisy=True))
    return out


def from_aliasing(doc):
    return [metric(f"aliasing.{r['module']}.{int(r['frequency_hz'])}", "Aliasing", r["worst_alias_db"], "dB",
                   "lower", r["limit_db"]) for r in doc["rows"]]


def from_golden_deltas(lines):
    deltas = {}
    for line in lines:
        line = line.strip()
        if line:
            d = json.loads(line)
            deltas[d["golden"]] = d  # a test run twice keeps its last reading
    out, worst = [], 0.0
    for name in sorted(deltas):
        d = deltas[name]
        diff, tol = d["max_abs_diff"], d["tolerance"]
        if diff >= 1e300:
            diff = math.inf
        out.append(metric(f"golden.{name}", "Golden deltas", diff, "max abs difference", "lower", tol))
        worst = max(worst, diff / tol if tol > 0 else (math.inf if diff > 0 else 0.0))
    if deltas:
        out.append(metric("golden.worst_share_of_tolerance", "Golden deltas", worst, "share of tolerance", "lower",
                          1.0))
    return out


def collect(directory: Path):
    metrics, missing, version = [], [], None

    def load(name):
        path = directory / name
        if not path.exists():
            missing.append(name)
            return None
        return json.loads(path.read_text())

    if (doc := load("conformance-48000.json")) is not None:
        metrics += from_conformance(doc)
    tpe = sorted(glob.glob(str(directory / "truepeak-error-*.json")))
    if not tpe:
        missing.append("truepeak-error-*.json")
    for path in tpe:
        metrics += from_truepeak_error(json.loads(Path(path).read_text()))
    if (doc := load("truepeak-gate.json")) is not None:
        metrics += from_truepeak_gate(doc)
    if (doc := load("bench.json")) is not None:
        metrics += from_bench(doc)
        version = doc.get("version")
    if (doc := load("aliasing.json")) is not None:
        metrics += from_aliasing(doc)
    golden = directory / "golden-deltas.jsonl"
    if golden.exists():
        metrics += from_golden_deltas(golden.read_text().splitlines())
    else:
        missing.append(golden.name)
    return metrics, missing, version


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("--dir", default=".", help="folder holding the measurement files")
    p.add_argument("--platform", required=True, help="e.g. 'macOS arm64'")
    p.add_argument("--out", required=True)
    p.add_argument("--commit", default=os.environ.get("GITHUB_SHA", ""))
    p.add_argument("--ref", default=os.environ.get("GITHUB_REF_NAME", ""))
    p.add_argument("--run-id", default=os.environ.get("GITHUB_RUN_ID", ""))
    p.add_argument("--date", default=None, help="ISO 8601; default now (UTC)")
    args = p.parse_args(argv)

    metrics, missing, version = collect(Path(args.dir))
    ids = [m["id"] for m in metrics]
    if len(ids) != len(set(ids)):
        sys.exit("collect: duplicate metric ids")
    doc = {
        "schema": SCHEMA,
        "commit": args.commit,
        "ref": args.ref,
        "run_id": args.run_id,
        "date": args.date or dt.datetime.now(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "platform": args.platform,
        "version": version,
        "missing": missing,
        "metrics": metrics,
    }
    Path(args.out).write_text(json.dumps(doc, indent=1) + "\n")
    print(f"{len(metrics)} metrics for {args.platform}" + (f"; missing: {', '.join(missing)}" if missing else ""))
    return 0


if __name__ == "__main__":
    sys.exit(main())
