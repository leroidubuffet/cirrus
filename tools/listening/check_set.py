#!/usr/bin/env python3
"""Checks the listening test set's manifest and audio (issue #15).

The set is 15 to 20 masters that every blind listening test draws from
(docs/listening.md). Its audio is licensed track by track and never goes in
this repository; the manifest says what each track is, why it is in the set
and where to listen, and this script checks both:

    check_set.py MANIFEST
        The manifest alone: fields, counts and category coverage.
    check_set.py MANIFEST --audio DIR
        Also every file in DIR: present, a WAV of the stated rate and
        channels, long enough for its excerpt, and matching its sha256.
        DIR must not be inside a git working tree.
    check_set.py MANIFEST --audio DIR --write-hashes
        Records each file's sha256 in the manifest, so later checks notice
        a file that was replaced or re-exported.
    check_set.py MANIFEST --blind-commands A_DIR B_DIR OUT_DIR
        Prints a cirrus-cli blind make command per track, comparing the
        renders A_DIR/<id>.wav and B_DIR/<id>.wav at the track's excerpt.

--draft reports the count and coverage rules, and fields still holding a
<placeholder>, as warnings, for a set still being assembled. Exit code 0 when the set passes, 1 when it does not, 2 for
a usage error. Standard library only.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import shlex
import struct
import sys
from pathlib import Path

SCHEMA = 1
MIN_TRACKS, MAX_TRACKS = 15, 20
MIN_TORTURE = 3
MIN_EXCERPT, MAX_EXCERPT = 5.0, 60.0

CATEGORIES = {
    "transients": "sharp drums and percussion: smeared attacks, limiter pumping",
    "low-end": "sub bass, kick and bass together: bass distortion, gain modulated by the low end",
    "high-frequency": "sibilant vocals, cymbals, bright synths: aliasing, harshness, inter-sample peaks",
    "sparse": "solo voice, piano or acoustic: noise, pumping and any colour are exposed",
    "dense": "loud, dense mixes: what pushing the loudness costs",
    "stereo": "wide or phase-heavy mixes: image changes, mono problems",
    "dynamic": "wide loudness range (classical, film, jazz): level riding over long spans",
    "torture": "material that breaks processors: pre-clipped masters, inter-sample overs, near-Nyquist content",
}
REQUIRED = ("id", "title", "artist", "file", "categories", "listen_for", "excerpt", "licence", "sample_rate",
            "channels")
ID_PATTERN = re.compile(r"^[a-z0-9][a-z0-9-]{0,39}$")


class Report:
    def __init__(self, draft):
        self.draft, self.errors, self.warnings = draft, [], []

    def error(self, msg):
        self.errors.append(msg)

    def rule(self, msg):
        """A count or coverage rule: a warning in a draft, an error otherwise."""
        (self.warnings if self.draft else self.errors).append(msg)


# ---- WAV -------------------------------------------------------------------------------

def wav_info(path: Path):
    """(format, channels, sample_rate, bits, frames) of a RIFF WAV. Raises ValueError."""
    with path.open("rb") as f:
        head = f.read(12)
        if len(head) < 12 or head[:4] != b"RIFF" or head[8:12] != b"WAVE":
            raise ValueError("not a RIFF WAV file")
        fmt = None
        while True:
            chunk = f.read(8)
            if len(chunk) < 8:
                raise ValueError("no data chunk")
            cid, size = chunk[:4], struct.unpack("<I", chunk[4:])[0]
            if cid == b"fmt ":
                body = f.read(size)
                if len(body) < 16:
                    raise ValueError("short fmt chunk")
                tag, channels, rate, _, align, bits = struct.unpack("<HHIIHH", body[:16])
                if tag == 0xFFFE and len(body) >= 26:
                    tag = struct.unpack("<H", body[24:26])[0]
                fmt = ("pcm" if tag == 1 else "float" if tag == 3 else f"format {tag}", channels, rate, bits, align)
            elif cid == b"data":
                if fmt is None:
                    raise ValueError("data before fmt")
                kind, channels, rate, bits, align = fmt
                if align == 0:
                    raise ValueError("block align is 0")
                return kind, channels, rate, bits, size // align
            else:
                f.seek(size + (size & 1), 1)
            if cid == b"fmt " and size & 1:
                f.seek(1, 1)


def sha256(path: Path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()


def inside_git_tree(path: Path):
    for p in [path.resolve(), *path.resolve().parents]:
        if (p / ".git").exists():
            return p
    return None


# ---- Checks ----------------------------------------------------------------------------

def check_manifest(doc, report):
    if doc.get("schema") != SCHEMA:
        report.error(f"schema must be {SCHEMA}")
    tracks = doc.get("tracks")
    if not isinstance(tracks, list):
        report.error("tracks must be a list")
        return []

    ids, files = set(), set()
    for n, t in enumerate(tracks, 1):
        where = f"track {n} ({t.get('id', 'no id')})"
        missing = [k for k in REQUIRED if k not in t or t[k] in (None, "", [])]
        if missing:
            report.error(f"{where}: missing {', '.join(missing)}")
            continue
        placeholders = [k for k in ("title", "artist", "licence") if str(t[k]).startswith("<")]
        if placeholders:
            report.rule(f"{where}: {', '.join(placeholders)} still a placeholder")
        if not ID_PATTERN.match(t["id"]):
            report.error(f"{where}: id must be lower case letters, digits and hyphens, at most 40")
        if t["id"] in ids:
            report.error(f"{where}: id used twice")
        if t["file"] in files:
            report.error(f"{where}: file used twice")
        ids.add(t["id"])
        files.add(t["file"])
        if Path(t["file"]).is_absolute() or ".." in Path(t["file"]).parts:
            report.error(f"{where}: file must be relative to the audio folder")
        unknown = [c for c in t["categories"] if c not in CATEGORIES]
        if unknown:
            report.error(f"{where}: unknown categories {', '.join(unknown)}; use {', '.join(CATEGORIES)}")
        ex = t["excerpt"]
        if not isinstance(ex, dict) or not {"start", "seconds"} <= ex.keys():
            report.error(f"{where}: excerpt needs start and seconds")
        elif ex["start"] < 0 or not MIN_EXCERPT <= ex["seconds"] <= MAX_EXCERPT:
            report.error(f"{where}: excerpt must start at 0 s or later and last {MIN_EXCERPT:g} to {MAX_EXCERPT:g} s")
        if t["channels"] not in (1, 2):
            report.error(f"{where}: channels must be 1 or 2")
        sha = t.get("sha256")
        if sha is not None and not re.fullmatch(r"[0-9a-f]{64}", sha):
            report.error(f"{where}: sha256 must be 64 lower-case hex digits or null")

    if not MIN_TRACKS <= len(tracks) <= MAX_TRACKS:
        report.rule(f"the set has {len(tracks)} tracks; it needs {MIN_TRACKS} to {MAX_TRACKS}")
    covered = {c for t in tracks for c in t.get("categories", [])}
    for c in CATEGORIES:
        if c not in covered:
            report.rule(f"no track covers {c} ({CATEGORIES[c]})")
    torture = sum(1 for t in tracks if "torture" in t.get("categories", []))
    if torture < MIN_TORTURE:
        report.rule(f"{torture} torture tracks; the set needs at least {MIN_TORTURE}")
    rates = {t.get("sample_rate") for t in tracks}
    if 44100 not in rates:
        report.rule("no track at 44.1 kHz, the rate most releases use")
    if not any(isinstance(r, int) and r >= 88200 for r in rates):
        report.rule("no track at 88.2 kHz or above, where oversampling and filters behave differently")
    return tracks


def check_audio(tracks, audio_dir: Path, report, write_hashes):
    repo = inside_git_tree(audio_dir)
    if repo is not None:
        report.error(f"the audio folder is inside the git working tree {repo}: keep licensed audio out of "
                     "every repository")
        return False
    changed = False
    for t in tracks:
        if any(k not in t for k in REQUIRED):
            continue
        where = f"{t['id']}"
        path = audio_dir / t["file"]
        if not path.is_file():
            report.error(f"{where}: {path} not found")
            continue
        try:
            kind, channels, rate, bits, frames = wav_info(path)
        except (ValueError, struct.error) as e:
            report.error(f"{where}: {path.name}: {e}")
            continue
        if kind not in ("pcm", "float"):
            report.error(f"{where}: {kind} WAV; use PCM or float")
        if rate != t["sample_rate"] or channels != t["channels"]:
            report.error(f"{where}: file is {channels} ch at {rate} Hz, the manifest says "
                         f"{t['channels']} ch at {t['sample_rate']} Hz")
        seconds = frames / rate if rate else 0.0
        ex = t["excerpt"]
        if ex["start"] + ex["seconds"] > seconds + 1e-9:
            report.error(f"{where}: the excerpt ends at {ex['start'] + ex['seconds']:g} s; the file lasts {seconds:.1f} s")
        digest = sha256(path)
        if t.get("sha256") is None:
            if write_hashes:
                t["sha256"] = digest
                changed = True
            else:
                report.warnings.append(f"{where}: no sha256 recorded; run with --write-hashes")
        elif t["sha256"] != digest:
            report.error(f"{where}: {path.name} does not match its recorded sha256 (replaced or re-exported?)")
    return changed


def blind_commands(tracks, a_dir, b_dir, out_dir, cli="cirrus-cli"):
    lines = []
    for t in tracks:
        ex = t["excerpt"]
        a, b = str(Path(a_dir) / f"{t['id']}.wav"), str(Path(b_dir) / f"{t['id']}.wav")
        out = str(Path(out_dir) / t["id"])
        lines.append(" ".join([cli, "blind", "make", shlex.quote(a), shlex.quote(b), shlex.quote(out),
                               "--start", f"{ex['start']:g}", "--seconds", f"{ex['seconds']:g}"]))
    return lines


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("manifest")
    p.add_argument("--audio", help="folder holding the set's audio")
    p.add_argument("--write-hashes", action="store_true")
    p.add_argument("--draft", action="store_true", help="count and coverage rules are warnings")
    p.add_argument("--blind-commands", nargs=3, metavar=("A_DIR", "B_DIR", "OUT_DIR"))
    args = p.parse_args(argv)
    if args.write_hashes and not args.audio:
        p.error("--write-hashes needs --audio")

    path = Path(args.manifest)
    try:
        doc = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        print(f"check_set: cannot read {path}: {e}", file=sys.stderr)
        return 2

    report = Report(args.draft)
    tracks = check_manifest(doc, report)
    if args.audio:
        if check_audio(tracks, Path(args.audio), report, args.write_hashes):
            path.write_text(json.dumps(doc, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
            print(f"recorded sha256 in {path}")

    if args.blind_commands:
        if report.errors:
            print("\n".join(f"error: {e}" for e in report.errors), file=sys.stderr)
            return 1
        print("\n".join(blind_commands(tracks, *args.blind_commands)))
        return 0

    for w in report.warnings:
        print(f"warning: {w}")
    for e in report.errors:
        print(f"error: {e}")
    counts = {c: sum(1 for t in tracks if c in t.get("categories", [])) for c in CATEGORIES}
    print(f"{len(tracks)} tracks; " + ", ".join(f"{c} {n}" for c, n in counts.items()))
    print("PASS" if not report.errors else f"FAIL: {len(report.errors)} problems")
    return 0 if not report.errors else 1


if __name__ == "__main__":
    sys.exit(main())
