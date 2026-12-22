"""Tests for the CI metrics export and trend view (issue #14)."""

import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))

import collect  # noqa: E402
import trend  # noqa: E402


def write(path, doc):
    path.write_text(json.dumps(doc) if not isinstance(doc, str) else doc)


def measurement_dir(tmp_path, alias=-102.7, cpu=2.6, golden_diff=1.2e-7):
    write(tmp_path / "conformance-48000.json", {
        "sample_rate": 48000, "results": [
            {"pass": True, "checks": [{"measured": -23.05, "expected": -23, "tolerance_below": 0.1,
                                       "tolerance_above": 0.1, "pass": True}]},
            {"pass": True, "checks": [{"measured": 5.2, "expected": 5, "tolerance_below": 1, "tolerance_above": 1,
                                       "pass": True}]}]})
    write(tmp_path / "truepeak-error-48000.json", {"sample_rate": 48000, "band_worst_under_read_db": -0.47,
                                                   "band_worst_over_read_db": 0.001,
                                                   "published_max_under_read_db": 0.48})
    write(tmp_path / "truepeak-gate.json", {"ceiling_dbtp": -1, "rows": [
        {"output_dbtp": -1.03, "holds": True, "aac_256_dbtp": -0.5, "vorbis_320_dbtp": -0.9},
        {"output_dbtp": -1.2, "holds": True, "aac_256_dbtp": None, "vorbis_320_dbtp": -0.7}]})
    write(tmp_path / "bench.json", {"version": "0.1.0-dev.abc", "cpu_percent": [
        {"chain": "full", "rate": 48000, "percent": cpu}, {"chain": "limiter", "rate": 48000, "percent": 1.2}],
        "callback_ms": {"p999": 0.05, "worst": 0.06},
        "linear_callback_ms": [{"engine": "eq_linear", "rate": 48000, "mean": 0.01, "p999": 0.02, "worst": 0.021,
                                "raw_worst": 0.05}]})
    write(tmp_path / "aliasing.json", {"rows": [
        {"module": "clip-hard", "frequency_hz": 1000, "worst_alias_db": alias, "limit_db": -100, "pass": True}]})
    write(tmp_path / "golden-deltas.jsonl",
          f'{{"golden": "clipper/hard", "max_abs_diff": {golden_diff}, "tolerance": 1e-06}}\n'
          '{"golden": "dither/flat16_44100", "max_abs_diff": 0, "tolerance": 0}\n')
    return tmp_path


def collected(tmp_path, platform="macOS arm64", commit="c1", date="2026-12-01T00:00:00Z", **kw):
    d = measurement_dir(tmp_path, **kw)
    out = tmp_path / f"metrics-{commit}-{platform.replace(' ', '_')}.json"
    collect.main(["--dir", str(d), "--platform", platform, "--out", str(out), "--commit", commit, "--date", date])
    return out, json.loads(out.read_text())


def by_id(doc):
    return {m["id"]: m for m in doc["metrics"]}


def test_collect_reads_every_measurement(tmp_path):
    _, doc = collected(tmp_path)
    m = by_id(doc)
    assert doc["missing"] == [] and doc["version"] == "0.1.0-dev.abc"
    assert m["conformance.48000.cases_failed"]["value"] == 0
    assert math.isclose(m["conformance.48000.tolerance_used"]["value"], 0.5)
    assert m["truepeak_error.48000.worst_under_read"]["limit"] == -0.48
    assert m["truepeak_gate.worst_output"]["value"] == -1.03
    assert m["bench.callback.eq_linear.48000.worst"]["value"] == 0.021
    assert m["truepeak_gate.worst_aac_256"]["value"] == -0.5  # a missing codec reading is skipped
    assert math.isclose(m["bench.render_speed.full.48000"]["value"], 100 / 2.6)
    assert m["bench.callback.worst"]["noisy"] and not m["aliasing.clip-hard.1000"]["noisy"]
    assert m["aliasing.clip-hard.1000"]["limit"] == -100
    assert math.isclose(m["golden.worst_share_of_tolerance"]["value"], 0.12)


def test_collect_lists_missing_files(tmp_path):
    (tmp_path / "golden-deltas.jsonl").write_text("")
    out = tmp_path / "m.json"
    collect.main(["--dir", str(tmp_path), "--platform", "x", "--out", str(out)])
    doc = json.loads(out.read_text())
    assert "bench.json" in doc["missing"] and "truepeak-error-*.json" in doc["missing"]
    assert doc["metrics"] == []


def test_failed_golden_is_infinite_and_failing(tmp_path):
    _, doc = collected(tmp_path, golden_diff=1e300)
    m = by_id(doc)["golden.clipper/hard"]
    assert m["value"] is None and trend.past_limit(m)


def test_changes_are_judged_by_direction_and_noise():
    base = {"value": -100.0, "better": "lower", "noisy": False, "limit": None}
    assert trend.change(base, dict(base, value=-100.0)) is None
    assert trend.change(base, dict(base, value=-99.9)) == "worse"
    assert trend.change(base, dict(base, value=-101.0)) == "better"
    timing = {"value": 2.0, "better": "lower", "noisy": True, "limit": None}
    assert trend.change(timing, dict(timing, value=2.4)) is None
    assert trend.change(timing, dict(timing, value=2.6)) == "worse"
    assert trend.past_limit({"value": -0.5, "better": "higher", "limit": -0.48})
    assert not trend.past_limit({"value": -101.0, "better": "lower", "limit": -100})


def test_history_keeps_one_entry_per_commit_and_platform(tmp_path):
    docs = []
    for i, commit in enumerate(["a", "b", "c", "c"]):
        out, _ = collected(tmp_path, commit=commit, date=f"2026-12-0{i + 1}T00:00:00Z", cpu=2.0 + i)
        docs.append(str(out))
    hist = tmp_path / "h.json"
    trend.main(["update", "--add", *docs, "--out", str(hist), "--max", "2"])
    entries = json.loads(hist.read_text())["entries"]
    assert [e["commit"] for e in entries] == ["b", "c"]
    assert by_id(entries[-1])["bench.cpu.full.48000"]["value"] == 5.0  # the newest c replaces the older


def test_render_draws_every_metric_and_flags_regressions(tmp_path):
    a, _ = collected(tmp_path, commit="a", date="2026-12-01T00:00:00Z")
    b, _ = collected(tmp_path, commit="b", date="2026-12-02T00:00:00Z", alias=-99.0)
    hist, page, md = tmp_path / "h.json", tmp_path / "t.html", tmp_path / "s.md"
    trend.main(["update", "--add", str(a), str(b), "--out", str(hist)])
    trend.main(["render", "--history", str(hist), "--html", str(page), "--markdown-out", str(md)])
    text = page.read_text()
    assert "aliasing.clip-hard.1000" in text and "<polyline" in text and "class='num fail'" in text
    summary = md.read_text()
    assert "❌ failing | `aliasing.clip-hard.1000` | -102.7 | -99 dB | -100" in summary
    assert "bench.cpu" not in summary  # unchanged timings are not listed


def test_compare_reports_a_pull_request_against_main(tmp_path):
    a, _ = collected(tmp_path, commit="a")
    pr, _ = collected(tmp_path, commit="pr", golden_diff=5e-7)
    hist, md = tmp_path / "h.json", tmp_path / "s.md"
    trend.main(["update", "--add", str(a), "--out", str(hist)])
    trend.main(["render", "--history", str(hist), "--markdown-out", str(md), "--compare", str(pr)])
    assert "🔻 worse | `golden.clipper/hard`" in md.read_text()


def test_compare_without_history(tmp_path):
    pr, _ = collected(tmp_path, commit="pr")
    md = tmp_path / "s.md"
    trend.main(["render", "--history", str(tmp_path / "none.json"), "--markdown-out", str(md), "--compare", str(pr)])
    assert "No history for this platform yet" in md.read_text()
