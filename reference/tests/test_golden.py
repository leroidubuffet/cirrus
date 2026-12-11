import json

import numpy as np

from cirrus_ref import golden


def test_write_then_check_round_trip(tmp_path):
    golden.write(tmp_path)
    assert golden.check(tmp_path) == []
    manifest = json.loads((tmp_path / golden.MANIFEST).read_text())
    assert set(manifest["goldens"]) == {g.name for g in golden.GOLDENS}


def test_check_detects_changed_audio(tmp_path):
    golden.write(tmp_path)
    path = tmp_path / f"{golden.GOLDENS[0].name}.f32"
    data = np.fromfile(path, dtype="<f4")
    data[0] += 0.01
    data.tofile(path)
    assert any("differ" in p for p in golden.check(tmp_path))


def test_write_removes_stale_files(tmp_path):
    stale = tmp_path / "signals" / "old.f32"
    stale.parent.mkdir(parents=True)
    np.zeros(4, dtype="<f4").tofile(stale)
    golden.write(tmp_path)
    assert not stale.exists()


def test_committed_goldens_are_up_to_date():
    assert golden.check() == []


def test_check_treats_infinities_correctly(tmp_path):
    golden.write(tmp_path)
    name = "loudness/program_48000_momentary"
    path = tmp_path / f"{name}.f32"
    data = np.fromfile(path, dtype="<f4")
    assert np.isneginf(data[0])          # momentary is -inf before 400 ms
    assert golden.check(tmp_path) == []
    data[0] = -20.0
    data.tofile(path)
    assert any(name in p for p in golden.check(tmp_path))
    data[0] = np.inf
    data.tofile(path)
    assert any(name in p for p in golden.check(tmp_path))


def test_values_goldens_use_null_for_no_reading(tmp_path):
    golden.write(tmp_path)
    values = json.loads((tmp_path / "loudness/program_48000_values.json").read_text())
    assert values["integrated_lufs"] < 0
    path = tmp_path / "loudness/program_48000_values.json"
    values["plr_db"] = None
    path.write_text(json.dumps(values))
    assert any("program_48000_values" in p for p in golden.check(tmp_path))


def test_check_flags_stale_json(tmp_path):
    golden.write(tmp_path)
    (tmp_path / "loudness" / "old_values.json").write_text("{}")
    assert any("old_values.json" in p for p in golden.check(tmp_path))
