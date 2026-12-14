"""Tests for tools/beta/metrics.py. Run with: python3 -m pytest tools/beta (CI runs them in the
Reference job)."""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

import metrics  # noqa: E402

FORMS = HERE.parent.parent / ".github" / "ISSUE_TEMPLATE"


def body(answers: dict[str, str]) -> str:
    """An issue body as GitHub writes it for a submitted form."""
    return "\n\n".join(f"### {k}\n\n{v if v else '_No response_'}" for k, v in answers.items())


def session(n, tester, *, build="0.1.0-beta.1", role="Mastering engineer", sound="4 Slightly better",
            transparency="4 Barely audible", trust="4 I trust them, with a spot check", ease="3 Fine once learnt",
            minutes="20", paid="Yes", problems=()):
    checks = "\n".join(f"- [{'X' if p in problems else ' '}] {p}" for p in
                       ["Crash or hang", "Clicks, dropouts or other audio glitches"])
    return {
        "number": n,
        "title": f"[Beta session] {n}",
        "state": "OPEN",
        "author": {"login": tester},
        "labels": [{"name": "beta"}, {"name": "beta:session"}],
        "url": f"https://example.invalid/{n}",
        "body": body({
            "Build": build,
            "Your role": role,
            "Host": "REAPER",
            "Format": "VST3",
            "Computer and OS": "Mac",
            "Material": "Rock",
            "Destination": "Spotify",
            "Sound against your usual limiter": sound,
            "Transparency at the loudness you delivered": transparency,
            "Trust in the delivery checks": trust,
            "Ease of use": ease,
            "Minutes to a master you would deliver": minutes,
            "Would you use this build on paid work?": paid,
            "Problems during the session": checks,
            "What did Cirrus get wrong?": "",
            "What should change first?": "Nothing",
        }),
    }


def bug(n, *, severity="Has a workaround", crash=False, state="OPEN", build="0.1.0-beta.1"):
    return {
        "number": n,
        "title": f"[Beta bug] {n}",
        "state": state,
        "author": {"login": "tester"},
        "labels": [{"name": "beta"}, {"name": "bug"}],
        "url": f"https://example.invalid/{n}",
        "body": body({
            "Build": build,
            "Severity": severity,
            "Crash": f"- [{'X' if crash else ' '}] Cirrus or the host crashed or hung",
            "Host": "Logic Pro",
            "Format": "AU",
            "Computer and OS": "Mac",
            "Sample rate and buffer size": "",
            "What happened, and what you expected": "It broke",
            "Steps to reproduce": "",
        }),
    }


def test_sections_reads_form_bodies():
    s = metrics.sections("### Build\r\n\r\n0.1.0-beta.1\r\n\r\n### Minutes\r\n\r\n_No response_\r\n")
    assert s == {"Build": "0.1.0-beta.1", "Minutes": ""}


def test_parse_counts_sessions_and_bugs():
    issues = [session(1, "a"), bug(2, crash=True), {"number": 3, "labels": [{"name": "beta"}], "body": "free text"},
              {"number": 4, "labels": [{"name": "enhancement"}], "body": ""}]
    data = metrics.parse(issues)
    assert [s.number for s in data.sessions] == [1]
    assert data.sessions[0].ratings == {"sound": 4, "transparency": 4, "trust": 4, "ease": 3}
    assert data.sessions[0].minutes == 20
    assert [b.number for b in data.bugs] == [2]
    assert data.bugs[0].crash and data.bugs[0].open and data.bugs[0].severity == "Has a workaround"
    assert data.skipped == [3]  # labelled beta but not a form; issue 4 is not beta at all


def test_exit_criteria_pass_only_when_all_are_met():
    good = [session(n, t) for n, t in enumerate(["a", "a", "a", "b", "b", "b"], start=1)]
    assert all(c.passed for c in metrics.criteria(metrics.parse(good)))

    # One engineer short.
    few = [s for s in good if s["author"]["login"] == "a"]
    assert not metrics.criteria(metrics.parse(few))[0].passed

    # An open crash blocks; once closed it does not.
    assert not metrics.criteria(metrics.parse(good + [bug(10, crash=True)]))[-1].passed
    assert metrics.criteria(metrics.parse(good + [bug(10, crash=True, state="CLOSED")]))[-1].passed

    # Low sound ratings fail their criterion.
    poor = [session(n, t, sound="2 Slightly worse") for n, t in enumerate(["a", "a", "a", "b", "b", "b"], 1)]
    by_name = {c.name: c for c in metrics.criteria(metrics.parse(poor))}
    assert not by_name["Mean rating: Sound against your usual limiter"].passed


def test_report_and_build_filter(tmp_path, capsys):
    issues = [session(1, "a"), session(2, "b", build="0.1.0-beta.2", minutes=""), bug(3, severity="Blocks work")]
    path = tmp_path / "issues.json"
    path.write_text(json.dumps(issues))

    assert metrics.main(["--input", str(path)]) == 0
    out = capsys.readouterr().out
    assert "2 session reports and 1 bug reports" in out
    assert "| 0.1.0-beta.2 | 1 |" in out
    assert "#3" in out  # listed as an open blocker

    assert metrics.main(["--input", str(path), "--build", "0.1.0-beta.2", "--check"]) == 1
    out = capsys.readouterr().out
    assert "1 session reports and 0 bug reports" in out


def test_forms_still_have_the_fields_the_script_reads():
    """Renaming a form field would silently stop it being counted."""
    labels = set()
    for form in FORMS.glob("beta-*.yml"):
        labels |= set(re.findall(r"^\s+label: (.+)$", form.read_text(), flags=re.MULTILINE))
    labels = {label.strip().strip('"') for label in labels}
    needed = set(metrics.RATINGS.values()) | {
        "Build", "Your role", "Host", "Format", "Destination", "Severity", "Crash",
        "Minutes to a master you would deliver", "Would you use this build on paid work?",
        "Problems during the session",
    }
    assert needed <= labels, needed - labels
