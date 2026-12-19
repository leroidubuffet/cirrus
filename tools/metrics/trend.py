#!/usr/bin/env python3
"""Keeps the history of CI metrics and draws its trends (issue #14).

    trend.py update --history old.json --add metrics.json ... --out history.json
        Adds the metrics files that collect.py wrote to a history (a missing
        --history starts a new one). One entry per commit and platform; the
        newest --max entries per platform are kept.

    trend.py render --history history.json [--html trend.html] [--markdown-out F]
                    [--compare metrics.json ...]
        --html writes a self-contained page: for every metric and platform, the
        latest value, its limit and a sparkline of the history.
        --markdown-out appends what changed in the newest entry of each platform
        against the one before it, or, with --compare, what the given metrics
        (a pull request's) change against the newest entry of the history.

A change is flagged as worse when it moves against the metric's better
direction: by any amount for deterministic metrics, and by more than 25 % for
timings (noisy), which vary from run to run on shared machines. Values past
their limit are flagged as failing whatever the history says.

Standard library only.
"""

from __future__ import annotations

import argparse
import html
import json
import math
import sys
from pathlib import Path

SCHEMA = 1
NOISY_TOLERANCE = 0.25
EXACT_TOLERANCE = 1e-9


# ---- History ---------------------------------------------------------------------------

def load_history(path):
    if path is None or not Path(path).exists():
        return {"schema": SCHEMA, "entries": []}
    doc = json.loads(Path(path).read_text())
    if doc.get("schema") != SCHEMA:
        raise SystemExit(f"trend: {path} has schema {doc.get('schema')}, expected {SCHEMA}")
    return doc


def update(history, new_docs, keep):
    entries = {(e["commit"], e["platform"]): e for e in history["entries"]}
    for doc in new_docs:
        if doc.get("schema") != SCHEMA:
            raise SystemExit(f"trend: metrics file has schema {doc.get('schema')}, expected {SCHEMA}")
        entries[(doc["commit"], doc["platform"])] = doc
    by_platform = {}
    for e in sorted(entries.values(), key=lambda e: e["date"]):
        by_platform.setdefault(e["platform"], []).append(e)
    kept = [e for es in by_platform.values() for e in es[-keep:]]
    return {"schema": SCHEMA, "entries": sorted(kept, key=lambda e: (e["date"], e["platform"]))}


def series(history):
    """{platform: [entries oldest first]}"""
    out = {}
    for e in sorted(history["entries"], key=lambda e: e["date"]):
        out.setdefault(e["platform"], []).append(e)
    return out


# ---- Judging changes -------------------------------------------------------------------

def past_limit(m):
    v, lim = m["value"], m["limit"]
    if lim is None:
        return False
    if v is None:
        return True
    return v < lim if m["better"] == "higher" else v > lim


def change(before, after):
    """'worse', 'better', 'changed' or None (no meaningful change)."""
    a, b = before["value"], after["value"]
    if a is None or b is None:
        return None if a is b else "changed"
    if after["noisy"]:
        scale = max(abs(a), 1e-12)
        if abs(b - a) <= NOISY_TOLERANCE * scale:
            return None
    elif abs(b - a) <= EXACT_TOLERANCE * max(1.0, abs(a)):
        return None
    if after["better"] == "none":
        return "changed"
    improved = b < a if after["better"] == "lower" else b > a
    return "better" if improved else "worse"


def fmt(v):
    if v is None:
        return "none"
    if isinstance(v, int) or (isinstance(v, float) and v.is_integer() and abs(v) < 1e6):
        return str(int(v))
    if v != 0 and (abs(v) < 1e-3 or abs(v) >= 1e6):
        return f"{v:.3g}"
    return f"{v:.4g}"


def diff_rows(before_doc, after_doc):
    before = {m["id"]: m for m in before_doc["metrics"]}
    rows = []
    for m in after_doc["metrics"]:
        b = before.get(m["id"])
        kind = "new" if b is None else change(b, m)
        if past_limit(m):
            kind = "failing"
        if kind:
            rows.append((kind, m, b))
    for mid in sorted(set(before) - {m["id"] for m in after_doc["metrics"]}):
        rows.append(("removed", before[mid], before[mid]))
    order = {"failing": 0, "worse": 1, "changed": 2, "better": 3, "new": 4, "removed": 5}
    return sorted(rows, key=lambda r: (order[r[0]], r[1]["id"]))


def markdown_diff(label, before_doc, after_doc):
    rows = diff_rows(before_doc, after_doc)
    head = f"#### {label}\n\n"
    if before_doc is after_doc:
        return head + "First entry in the history.\n\n"
    head += f"Against `{before_doc['commit'][:8]}` ({before_doc['date'][:10]}).\n\n"
    if not rows:
        return head + "No metric changed.\n\n"
    out = head + "| | Metric | Before | After | Limit |\n|---|---|---|---|---|\n"
    mark = {"failing": "❌ failing", "worse": "🔻 worse", "better": "✅ better", "changed": "changed",
            "new": "new", "removed": "removed"}
    for kind, m, b in rows:
        after = "" if kind == "removed" else f"{fmt(m['value'])} {m['unit']}"
        before = "" if b is None else fmt(b["value"])
        out += f"| {mark[kind]} | `{m['id']}` | {before} | {after} | {fmt(m['limit']) if m['limit'] is not None else ''} |\n"
    return out + "\n"


# ---- HTML ------------------------------------------------------------------------------

def sparkline(values, limit, width=220, height=36):
    points = [(i, v) for i, v in enumerate(values) if v is not None and math.isfinite(v)]
    if not points:
        return ""
    ys = [v for _, v in points] + ([limit] if limit is not None else [])
    lo, hi = min(ys), max(ys)
    if hi - lo < 1e-12:
        lo, hi = lo - 1, hi + 1
    n = max(len(values) - 1, 1)

    def xy(i, v):
        return 4 + (width - 8) * i / n, height - 4 - (height - 8) * (v - lo) / (hi - lo)

    path = " ".join(f"{x:.1f},{y:.1f}" for x, y in (xy(i, v) for i, v in points))
    svg = f'<svg width="{width}" height="{height}" role="img">'
    if limit is not None:
        _, ly = xy(0, limit)
        svg += f'<line x1="0" x2="{width}" y1="{ly:.1f}" y2="{ly:.1f}" class="limit"/>'
    svg += f'<polyline points="{path}" class="line"/>'
    lx, ly = xy(*points[-1])
    svg += f'<circle cx="{lx:.1f}" cy="{ly:.1f}" r="2.5" class="dot"/></svg>'
    return svg


PAGE = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>Cirrus CI metrics</title>
<style>
body {{ font: 14px/1.45 system-ui, sans-serif; margin: 2rem; color: #1d2433; background: #fbfbfd; }}
h1 {{ font-size: 1.4rem; margin-bottom: .2rem; }}
h2 {{ font-size: 1.05rem; margin-top: 2rem; border-bottom: 1px solid #d8dce6; padding-bottom: .3rem; }}
p.meta {{ color: #5b6478; margin-top: 0; }}
table {{ border-collapse: collapse; }}
th, td {{ padding: .3rem .7rem; text-align: left; vertical-align: middle; border-bottom: 1px solid #eceef3; }}
th {{ font-weight: 600; color: #5b6478; }}
td.num {{ font-variant-numeric: tabular-nums; white-space: nowrap; }}
td.fail {{ color: #b42318; font-weight: 600; }}
code {{ font-size: .85rem; }}
svg .line {{ fill: none; stroke: #3b5bdb; stroke-width: 1.5; }}
svg .dot {{ fill: #3b5bdb; }}
svg .limit {{ stroke: #b42318; stroke-dasharray: 3 3; stroke-width: 1; }}
@media (prefers-color-scheme: dark) {{
  body {{ background: #14161c; color: #e3e6ee; }}
  th, p.meta {{ color: #9aa3b5; }} th, td {{ border-color: #262a33; }} h2 {{ border-color: #333846; }}
  svg .line {{ stroke: #91a7ff; }} svg .dot {{ fill: #91a7ff; }} td.fail {{ color: #ff8a80; }}
}}
</style></head><body>
<h1>Cirrus CI metrics</h1>
<p class="meta">{summary}. Red dashes mark the limit. Timings come from shared CI runners, so only large changes in them mean anything.</p>
{body}
</body></html>
"""


def render_html(history):
    by_platform = series(history)
    platforms = sorted(by_platform)
    latest = {p: by_platform[p][-1] for p in platforms}
    # Metric order and metadata from the newest entries.
    meta = {}
    for p in platforms:
        for m in latest[p]["metrics"]:
            meta.setdefault(m["id"], m)
    groups = {}
    for mid, m in meta.items():
        groups.setdefault(m["group"], []).append(mid)

    body = ""
    for group in groups:
        body += f"<h2>{html.escape(group)}</h2>\n<table><tr><th>Metric</th><th>Limit</th>"
        body += "".join(f"<th colspan=2>{html.escape(p)}</th>" for p in platforms) + "</tr>\n"
        for mid in groups[group]:
            m = meta[mid]
            limit = "" if m["limit"] is None else html.escape(fmt(m["limit"]))
            body += f"<tr><td><code>{html.escape(mid)}</code><br><small>{html.escape(m['unit'])}, {m['better']} is better</small></td><td class=num>{limit}</td>"
            for p in platforms:
                values = [next((x["value"] for x in e["metrics"] if x["id"] == mid), None) for e in by_platform[p]]
                now = next((x for x in latest[p]["metrics"] if x["id"] == mid), None)
                cls = "num fail" if now is not None and past_limit(now) else "num"
                body += f"<td class='{cls}'>{html.escape(fmt(now['value'])) if now else ''}</td><td>{sparkline(values, m['limit'])}</td>"
            body += "</tr>\n"
        body += "</table>\n"
    summary = ", ".join(f"{p}: {len(by_platform[p])} runs, newest {latest[p]['commit'][:8]} on {latest[p]['date'][:10]}"
                        for p in platforms) or "No runs yet"
    return PAGE.format(summary=html.escape(summary), body=body)


# ---- Command line ----------------------------------------------------------------------

def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    sub = p.add_subparsers(dest="command", required=True)
    u = sub.add_parser("update")
    u.add_argument("--history")
    u.add_argument("--add", nargs="+", required=True)
    u.add_argument("--out", required=True)
    u.add_argument("--max", type=int, default=400, help="entries kept per platform")
    r = sub.add_parser("render")
    r.add_argument("--history")
    r.add_argument("--html")
    r.add_argument("--markdown-out")
    r.add_argument("--compare", nargs="+")
    args = p.parse_args(argv)

    history = load_history(args.history)
    if args.command == "update":
        docs = [json.loads(Path(f).read_text()) for f in args.add]
        new = update(history, docs, args.max)
        Path(args.out).write_text(json.dumps(new) + "\n")
        print(f"history: {len(new['entries'])} entries")
        return 0

    if args.html:
        Path(args.html).write_text(render_html(history))
    if args.markdown_out:
        by_platform = series(history)
        md = "### Metrics trend (#14)\n\n"
        if args.compare:
            md += "This run against the newest entry on main for each platform.\n\n"
            for f in args.compare:
                doc = json.loads(Path(f).read_text())
                base = by_platform.get(doc["platform"])
                md += markdown_diff(doc["platform"], base[-1], doc) if base else \
                    f"#### {doc['platform']}\n\nNo history for this platform yet.\n\n"
        else:
            for plat in sorted(by_platform):
                es = by_platform[plat]
                md += markdown_diff(plat, es[-2] if len(es) > 1 else es[-1], es[-1])
        with open(args.markdown_out, "a", encoding="utf-8") as out:
            out.write(md)
    return 0


if __name__ == "__main__":
    sys.exit(main())
