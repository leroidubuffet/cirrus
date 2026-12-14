#!/usr/bin/env python3
"""Beta metrics for the closed beta (issue #27) and its review (#31).

Counts the GitHub issues filed with the beta forms (.github/ISSUE_TEMPLATE/beta-*.yml) and
prints a Markdown summary: who tested, where, how each build was rated, and which bugs are
still open. Cirrus sends nothing home, so these reports are the only beta data there is.

    python3 tools/beta/metrics.py                      # reads the issues with gh
    python3 tools/beta/metrics.py --build 0.1.0-beta.2 # one build only
    python3 tools/beta/metrics.py --input issues.json  # from a saved gh issue list

Standard library only. The exit criteria it checks are in docs/beta/README.md.
"""

from __future__ import annotations

import argparse
import json
import re
import statistics
import subprocess
import sys
from collections import Counter
from dataclasses import dataclass, field

REPO = "leroidubuffet/cirrus"
FIELDS = "number,title,body,labels,state,author,createdAt,url"

RATINGS = {
    "sound": "Sound against your usual limiter",
    "transparency": "Transparency at the loudness you delivered",
    "trust": "Trust in the delivery checks",
    "ease": "Ease of use",
}

# Exit criteria (docs/beta/README.md). Proposed values: confirm or change them at the #31 review.
MIN_ENGINEERS = 2
MIN_SESSIONS_PER_ENGINEER = 3
MIN_MEAN_RATING = {"sound": 3.5, "transparency": 3.5, "trust": 3.5}
MIN_PAID_YES = 0.5


def sections(body: str | None) -> dict[str, str]:
    """Splits an issue-form body into {heading: answer}. GitHub writes each answer under a
    '### <label>' heading and writes '_No response_' for an empty one."""
    result: dict[str, str] = {}
    if not body:
        return result
    parts = re.split(r"^### +(.+?)\s*$", body.replace("\r\n", "\n"), flags=re.MULTILINE)
    for heading, text in zip(parts[1::2], parts[2::2]):
        text = text.strip()
        result[heading.strip()] = "" if text == "_No response_" else text
    return result


def rating(text: str) -> int | None:
    match = re.match(r"\s*([1-5])\b", text)
    return int(match.group(1)) if match else None


def minutes(text: str) -> float | None:
    match = re.search(r"\d+(?:[.,]\d+)?", text)
    return float(match.group(0).replace(",", ".")) if match else None


def ticked(text: str) -> list[str]:
    return [m.strip() for m in re.findall(r"^- \[[xX]\] +(.+)$", text, flags=re.MULTILINE)]


@dataclass
class Session:
    number: int
    tester: str
    build: str
    role: str
    host: str
    format: str
    destination: str
    ratings: dict[str, int | None]
    minutes: float | None
    paid: str
    problems: list[str]


@dataclass
class Bug:
    number: int
    tester: str
    build: str
    severity: str
    crash: bool
    host: str
    format: str
    open: bool
    title: str
    url: str


@dataclass
class Data:
    sessions: list[Session] = field(default_factory=list)
    bugs: list[Bug] = field(default_factory=list)
    skipped: list[int] = field(default_factory=list)  # beta issues not from a form


def parse(issues: list[dict]) -> Data:
    data = Data()
    for issue in issues:
        labels = {label["name"] for label in issue.get("labels", [])}
        if "beta" not in labels:
            continue
        s = sections(issue.get("body"))
        tester = (issue.get("author") or {}).get("login", "unknown")
        if "beta:session" in labels and "Build" in s and RATINGS["sound"] in s:
            data.sessions.append(
                Session(
                    number=issue["number"],
                    tester=tester,
                    build=s["Build"],
                    role=s.get("Your role", ""),
                    host=s.get("Host", ""),
                    format=s.get("Format", ""),
                    destination=s.get("Destination", ""),
                    ratings={key: rating(s.get(label, "")) for key, label in RATINGS.items()},
                    minutes=minutes(s.get("Minutes to a master you would deliver", "")),
                    paid=s.get("Would you use this build on paid work?", ""),
                    problems=ticked(s.get("Problems during the session", "")),
                )
            )
        elif "bug" in labels and "Build" in s and "Severity" in s:
            data.bugs.append(
                Bug(
                    number=issue["number"],
                    tester=tester,
                    build=s["Build"],
                    severity=s["Severity"].split(" (")[0],
                    crash=bool(ticked(s.get("Crash", ""))),
                    host=s.get("Host", ""),
                    format=s.get("Format", ""),
                    open=issue.get("state", "").upper() == "OPEN",
                    title=issue.get("title", ""),
                    url=issue.get("url", ""),
                )
            )
        else:
            data.skipped.append(issue["number"])
    return data


def only_build(data: Data, build: str) -> Data:
    return Data(
        sessions=[s for s in data.sessions if s.build == build],
        bugs=[b for b in data.bugs if b.build == build],
        skipped=data.skipped,
    )


def mean(values: list[int | float | None]) -> float | None:
    present = [v for v in values if v is not None]
    return statistics.fmean(present) if present else None


def fmt(value: float | None, digits: int = 1) -> str:
    return "n/a" if value is None else f"{value:.{digits}f}"


@dataclass
class Criterion:
    name: str
    target: str
    actual: str
    passed: bool


def criteria(data: Data) -> list[Criterion]:
    engineers = Counter(s.tester for s in data.sessions if s.role == "Mastering engineer")
    active = [t for t, n in engineers.items() if n >= MIN_SESSIONS_PER_ENGINEER]
    result = [
        Criterion(
            f"Mastering engineers with {MIN_SESSIONS_PER_ENGINEER} or more sessions",
            f">= {MIN_ENGINEERS}",
            str(len(active)),
            len(active) >= MIN_ENGINEERS,
        )
    ]
    for key, minimum in MIN_MEAN_RATING.items():
        value = mean([s.ratings[key] for s in data.sessions])
        result.append(Criterion(f"Mean rating: {RATINGS[key]}", f">= {minimum}", fmt(value), value is not None and value >= minimum))
    answered = [s for s in data.sessions if s.paid]
    share = sum(s.paid == "Yes" for s in answered) / len(answered) if answered else None
    result.append(
        Criterion(
            "Would use on paid work",
            f">= {MIN_PAID_YES:.0%}",
            "n/a" if share is None else f"{share:.0%}",
            share is not None and share >= MIN_PAID_YES,
        )
    )
    blocking = [b for b in data.bugs if b.open and (b.crash or b.severity.startswith("Blocks work"))]
    result.append(Criterion("Open crashes and blocking bugs", "0", str(len(blocking)), not blocking))
    return result


def report(data: Data, title: str) -> str:
    out: list[str] = [f"# {title}", ""]
    testers = {s.tester for s in data.sessions} | {b.tester for b in data.bugs}
    out.append(
        f"{len(data.sessions)} session reports and {len(data.bugs)} bug reports from {len(testers)} testers."
    )
    out.append("")

    out += ["## Exit criteria", "", "| Criterion | Target | Now | |", "|---|---|---|---|"]
    for c in criteria(data):
        out.append(f"| {c.name} | {c.target} | {c.actual} | {'pass' if c.passed else 'not yet'} |")
    out.append("")

    if data.sessions:
        out += ["## Ratings by build", "", "| Build | Sessions | Sound | Transparency | Trust | Ease | Median minutes | Paid work: yes |", "|---|---|---|---|---|---|---|---|"]
        for build in sorted({s.build for s in data.sessions}):
            group = [s for s in data.sessions if s.build == build]
            mins = [s.minutes for s in group if s.minutes is not None]
            yes = sum(s.paid == "Yes" for s in group)
            out.append(
                f"| {build} | {len(group)} | "
                + " | ".join(fmt(mean([s.ratings[k] for s in group])) for k in RATINGS)
                + f" | {fmt(statistics.median(mins), 0) if mins else 'n/a'} | {yes} of {len(group)} |"
            )
        out.append("")

        out += ["## Coverage", "", "| Host | Format | Sessions |", "|---|---|---|"]
        for (host, form), n in sorted(Counter((s.host, s.format) for s in data.sessions).items()):
            out.append(f"| {host} | {form} | {n} |")
        out.append("")
        roles = Counter(s.role for s in data.sessions)
        destinations = Counter(s.destination for s in data.sessions)
        out.append("Roles: " + ", ".join(f"{r} {n}" for r, n in sorted(roles.items())) + ".")
        out.append("Destinations: " + ", ".join(f"{d} {n}" for d, n in sorted(destinations.items())) + ".")
        out.append("")

        problems = Counter(p for s in data.sessions for p in s.problems)
        if problems:
            out += ["## Problems reported in sessions", "", "| Problem | Sessions |", "|---|---|"]
            for p, n in problems.most_common():
                out.append(f"| {p} | {n} |")
            out.append("")

    if data.bugs:
        out += ["## Bugs", "", "| Severity | Open | Closed |", "|---|---|---|"]
        for severity in sorted({b.severity for b in data.bugs}):
            group = [b for b in data.bugs if b.severity == severity]
            out.append(f"| {severity} | {sum(b.open for b in group)} | {sum(not b.open for b in group)} |")
        crashes = [b for b in data.bugs if b.crash]
        out.append("")
        out.append(f"Crashes reported: {len(crashes)}, {sum(b.open for b in crashes)} still open.")
        out.append("")
        blocking = [b for b in data.bugs if b.open and (b.crash or b.severity.startswith("Blocks work"))]
        if blocking:
            out += ["Open blockers:", ""]
            out += [f"- #{b.number} {b.title} ({b.build}, {b.host} {b.format})" for b in blocking]
            out.append("")

    if data.skipped:
        out.append(
            "Issues labelled beta that are not from a beta form, so not counted: "
            + ", ".join(f"#{n}" for n in data.skipped)
            + "."
        )
        out.append("")
    return "\n".join(out)


def fetch(repo: str) -> list[dict]:
    command = ["gh", "issue", "list", "-R", repo, "--label", "beta", "--state", "all", "--limit", "1000", "--json", FIELDS]
    return json.loads(subprocess.run(command, check=True, capture_output=True, text=True).stdout)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--repo", default=REPO)
    parser.add_argument("--input", help="JSON from: gh issue list --label beta --state all --json " + FIELDS)
    parser.add_argument("--build", help="only this build, for example 0.1.0-beta.2")
    parser.add_argument("--check", action="store_true", help="exit 1 unless every exit criterion passes")
    args = parser.parse_args(argv)

    if args.input:
        with open(args.input, encoding="utf-8") as f:
            issues = json.load(f)
    else:
        issues = fetch(args.repo)
    data = parse(issues)
    title = "Beta metrics"
    if args.build:
        data = only_build(data, args.build)
        title += f": {args.build}"
    print(report(data, title))
    if args.check:
        return 0 if all(c.passed for c in criteria(data)) else 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
