"""Tests for the listening test set checker (issue #15)."""

import json
import struct
import sys
from pathlib import Path

import pytest

sys.path.insert(0, str(Path(__file__).parent))

import check_set  # noqa: E402

EXAMPLE = Path(__file__).parent / "test-set.example.json"


def real_set():
    """The example with its placeholders filled in, as a finished set would be."""
    doc = json.loads(EXAMPLE.read_text())
    for t in doc["tracks"]:
        t["title"], t["artist"], t["licence"] = f"Title {t['id']}", "Artist", "Owned by the tester"
    return doc


def write_wav(path, rate, channels, seconds, fmt=1, bits=16, extensible=False, odd_chunk=False):
    frames = int(rate * seconds)
    align = channels * bits // 8
    data = bytes(frames * align)
    if extensible:
        fmt_body = struct.pack("<HHIIHHHHI", 0xFFFE, channels, rate, rate * align, align, bits, 22, bits, 0)
        fmt_body += struct.pack("<H", fmt) + b"\x00\x00\x00\x00\x10\x00\x80\x00\x00\xaa\x00\x38\x9b\x71"
    else:
        fmt_body = struct.pack("<HHIIHH", fmt, channels, rate, rate * align, align, bits)
    chunks = b"fmt " + struct.pack("<I", len(fmt_body)) + fmt_body
    if odd_chunk:
        chunks += b"LIST" + struct.pack("<I", 3) + b"abc\x00"  # odd size, padded
    chunks += b"data" + struct.pack("<I", len(data)) + data
    path.write_bytes(b"RIFF" + struct.pack("<I", 4 + len(chunks)) + b"WAVE" + chunks)


def audio_for(doc, folder, seconds_extra=1.0):
    folder.mkdir(exist_ok=True)
    for t in doc["tracks"]:
        ex = t["excerpt"]
        # 8-bit keeps the files small; the checker does not care about the bit depth.
        write_wav(folder / t["file"], t["sample_rate"], t["channels"], ex["start"] + ex["seconds"] + seconds_extra,
                  bits=8)
    return folder


def run(doc, tmp_path, *extra):
    manifest = tmp_path / "set.json"
    manifest.write_text(json.dumps(doc))
    return check_set.main([str(manifest), *extra]), manifest


def errors(doc, draft=False):
    report = check_set.Report(draft)
    check_set.check_manifest(doc, report)
    return report


def test_example_is_a_valid_draft_and_covers_every_category():
    doc = json.loads(EXAMPLE.read_text())
    assert errors(doc, draft=True).errors == []
    assert any("placeholder" in e for e in errors(doc).errors)
    assert errors(real_set()).errors == []


@pytest.mark.parametrize("change, message", [
    (lambda d: d["tracks"].pop(), "needs 15 to 20"),
    (lambda d: [t.update(categories=[c for c in t["categories"] if c != "stereo"] or ["dense"]) for t in d["tracks"]],
     "covers stereo"),
    (lambda d: d["tracks"][12]["categories"].remove("torture"), "torture tracks"),
    (lambda d: [t.update(sample_rate=48000) for t in d["tracks"] if t["sample_rate"] == 96000], "88.2 kHz"),
])
def test_count_and_coverage_rules(change, message):
    doc = real_set()
    doc["tracks"] = [t for t in doc["tracks"] if t["id"] != "voice-and-guitar"]  # 15 tracks that pass
    assert errors(doc).errors == []
    change(doc)
    assert any(message in e for e in errors(doc).errors)
    assert errors(doc, draft=True).errors == []


@pytest.mark.parametrize("change, message", [
    (lambda t: t.update(id="Drum Break"), "id must be"),
    (lambda t: t.update(categories=["vibes"]), "unknown categories"),
    (lambda t: t.update(excerpt={"start": 0, "seconds": 90}), "excerpt must"),
    (lambda t: t.update(file="../outside.wav"), "relative"),
    (lambda t: t.pop("licence"), "missing licence"),
    (lambda t: t.update(sha256="abc"), "sha256 must"),
])
def test_track_fields(change, message):
    doc = real_set()
    change(doc["tracks"][0])
    assert any(message in e for e in errors(doc, draft=True).errors)


def test_duplicate_ids_are_refused():
    doc = real_set()
    doc["tracks"][1]["id"] = doc["tracks"][0]["id"]
    assert any("id used twice" in e for e in errors(doc).errors)


def test_wav_info_reads_pcm_float_and_extensible(tmp_path):
    write_wav(tmp_path / "a.wav", 44100, 2, 1.0, odd_chunk=True)
    write_wav(tmp_path / "b.wav", 96000, 1, 0.5, fmt=3, bits=32, extensible=True)
    assert check_set.wav_info(tmp_path / "a.wav") == ("pcm", 2, 44100, 16, 44100)
    assert check_set.wav_info(tmp_path / "b.wav") == ("float", 1, 96000, 32, 48000)
    (tmp_path / "c.wav").write_bytes(b"not audio at all")
    with pytest.raises(ValueError):
        check_set.wav_info(tmp_path / "c.wav")


def test_audio_checks_and_hashes(tmp_path, monkeypatch):
    monkeypatch.setattr(check_set, "inside_git_tree", lambda p: None)
    doc = real_set()
    audio = audio_for(doc, tmp_path / "audio")
    code, manifest = run(doc, tmp_path, "--audio", str(audio), "--write-hashes")
    assert code == 0
    recorded = json.loads(manifest.read_text())
    assert all(len(t["sha256"]) == 64 for t in recorded["tracks"])

    # A re-exported file, a wrong rate and a short file are each caught.
    write_wav(audio / "drum-break.wav", 44100, 2, 85, bits=16)
    write_wav(audio / "solo-piano.wav", 48000, 2, 150, bits=8)
    write_wav(audio / "orchestral.wav", 96000, 2, 30, bits=8)
    (audio / "edm-drop.wav").unlink()
    report = check_set.Report(False)
    check_set.check_audio(recorded["tracks"], audio, report, write_hashes=False)
    text = "\n".join(report.errors)
    assert "drum-break: drum-break.wav does not match its recorded sha256" in text
    assert "solo-piano: file is 2 ch at 48000 Hz" in text
    assert "orchestral: the excerpt ends at 200 s" in text
    assert "edm-drop:" in text and "not found" in text


def test_audio_inside_a_repository_is_refused(tmp_path):
    (tmp_path / ".git").mkdir()
    audio = tmp_path / "set"
    audio.mkdir()
    report = check_set.Report(False)
    check_set.check_audio(real_set()["tracks"], audio, report, write_hashes=False)
    assert report.errors and "inside the git working tree" in report.errors[0]


def test_blind_commands_use_each_excerpt(tmp_path, capsys):
    code, _ = run(real_set(), tmp_path, "--blind-commands", "old", "new dir", "tests")
    lines = capsys.readouterr().out.splitlines()
    assert code == 0 and len(lines) == 16
    assert lines[0] == "cirrus-cli blind make old/drum-break.wav 'new dir/drum-break.wav' tests/drum-break --start 60 --seconds 20"
