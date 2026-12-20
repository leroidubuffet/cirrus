import math

import numpy as np
import pytest

from cirrus_ref import compressor, signals

FS = 48000


def program(seconds=2, gain=1.0):
    return signals.program(FS)[:, : FS * seconds].astype(np.float64) * gain


def db(v):
    return 20.0 * math.log10(v)


@pytest.mark.parametrize("kw", [
    {"ratio": 1.0, "threshold_db": -60.0},
    {"threshold_db": 0.0, "knee_db": 0.0},
    {"mix": 0.0, "threshold_db": -60.0, "ratio": 20.0},
    {"ratio": 1.0, "threshold_db": -40.0, "sidechain_hz": 120.0},
])
def test_null_settings_return_the_input_bit_for_bit(kw):
    x = program(gain=0.9)   # peaks under 0 dBFS
    y, r = compressor.compress(x, FS, **kw)
    assert np.array_equal(y, x)
    if kw.get("mix", 1.0) == 1.0:
        assert np.all(r == 0.0)


@pytest.mark.parametrize("ratio", [1.5, 2.0, 4.0, 20.0])
@pytest.mark.parametrize("knee", [0.0, 6.0, 12.0])
def test_static_curve_is_continuous_monotonic_and_reaches_its_slope(ratio, knee):
    levels = np.linspace(-60.0, 0.0, 6001)
    out = np.array([l - compressor.reduction_db(l, -24.0, ratio, knee) for l in levels])
    assert np.all(np.diff(out) > 0.0)                       # monotonic
    assert np.max(np.abs(np.diff(out))) < 0.0101            # continuous (step 0.01 dB)
    above = levels > -24.0 + knee / 2 + 1e-9
    assert np.allclose(np.diff(out[above]) / 0.01, 1.0 / ratio)
    below = levels < -24.0 - knee / 2 - 1e-9
    assert np.all(out[below] == levels[below])


@pytest.mark.parametrize("level_db", [-30.0, -21.0, -18.0, -6.0])
def test_steady_state_matches_the_curve(level_db):
    # A square wave has a constant |x|, so the detector settles to the curve exactly.
    n = np.arange(FS * 3)
    amp = 10 ** (level_db / 20)
    x = (amp * np.where((n // 50) % 2 == 0, 1.0, -1.0))[np.newaxis, :]
    _, r = compressor.compress(x, FS, -18.0, 4.0, 6.0, 10.0, 100.0, rms_ms=0.0)
    assert r[-1] == pytest.approx(compressor.reduction_db(level_db, -18.0, 4.0, 6.0), abs=1e-6)


def test_attack_and_release_times_are_one_pole_time_constants():
    x = np.full((1, FS * 2), 10 ** (-6 / 20))
    x[0, FS:] = 10 ** (-40 / 20)
    _, r = compressor.compress(x, FS, -18.0, 4.0, 0.0, 20.0, 150.0, adaptive=0.0, rms_ms=0.0)
    full = compressor.reduction_db(-6.0, -18.0, 4.0, 0.0)  # 9 dB
    tau_a = np.argmax(r >= full * (1 - math.exp(-1)))
    assert tau_a == pytest.approx(20e-3 * FS, abs=2)
    tau_r = np.argmax(r[FS:] <= r[FS - 1] * math.exp(-1))
    assert tau_r == pytest.approx(150e-3 * FS, abs=2)


def recovery_ms(hot_samples, adaptive):
    x = np.full((1, FS * 8), 0.01)
    x[0, FS:FS + hot_samples] = 0.5
    _, r = compressor.compress(x, FS, -24.0, 4.0, 6.0, 5.0, 100.0, adaptive, rms_ms=0.0)
    end = FS + hot_samples
    return np.argmax(r[end:] < 1.0) / FS * 1000


def test_release_adapts_to_how_long_the_compression_lasted():
    short, sustained = recovery_ms(FS // 100, 1.0), recovery_ms(3 * FS, 1.0)
    assert short < 400.0
    assert sustained > 2 * short
    # Without the slow detector, recovery from 13.5 dB to 1 dB takes ln(13.5) release time constants.
    assert recovery_ms(3 * FS, 0.0) == pytest.approx(100.0 * math.log(13.5), rel=0.01)


@pytest.mark.parametrize("level_db", [-24.0, -12.0])
def test_rms_detector_reads_a_sine_at_its_peak_level(level_db):
    n = np.arange(FS * 2)
    x = (10 ** (level_db / 20) * np.sin(2 * np.pi * 997.0 * n / FS))[np.newaxis, :]
    _, peak = compressor.compress(x, FS, -30.0, 4.0, 0.0, 10.0, 100.0, rms_ms=0.0)
    _, rms = compressor.compress(x, FS, -30.0, 4.0, 0.0, 10.0, 100.0, rms_ms=5.0)
    want = compressor.reduction_db(level_db, -30.0, 4.0, 0.0)
    assert np.mean(rms[FS:]) == pytest.approx(want, abs=0.05)
    # The peak detector follows the waveform through its zero crossings, so on a sine it settles
    # below the curve (docs/compressor.md); a constant |x| meets the curve exactly (test above).
    assert want - 1.5 < np.max(peak[FS:]) < want - 0.5


def test_rms_detector_is_linked_on_the_loudest_channel():
    n = np.arange(FS)
    loud = 0.5 * np.sin(2 * np.pi * 997.0 * n / FS)
    _, both = compressor.compress(np.stack([loud, loud]), FS, -24.0, 4.0)
    _, one = compressor.compress(np.stack([loud, 0.01 * loud]), FS, -24.0, 4.0)
    assert np.allclose(both, one, rtol=0, atol=1e-12)


@pytest.mark.parametrize("rms_ms", [0.0, 5.0])
def test_channels_are_linked(rms_ms):
    x = program(seconds=1)
    x[1] *= 0.1
    y, _ = compressor.compress(x, FS, -24.0, 4.0, rms_ms=rms_ms)
    g = y / np.where(x == 0, 1, x)
    nz = np.all(x != 0, axis=0)
    assert np.allclose(g[0, nz], g[1, nz], rtol=0, atol=1e-12)


def test_makeup_and_mix():
    x = program(seconds=1)
    y, r = compressor.compress(x, FS, -24.0, 4.0, makeup_db=6.0)
    expected = x * 10 ** ((6.0 - r) / 20)
    assert np.allclose(y, expected, rtol=1e-12, atol=0)
    half, r2 = compressor.compress(x, FS, -24.0, 4.0, mix=0.5)
    assert np.allclose(half, x * (0.5 + 0.5 * 10 ** (-r2 / 20)), rtol=1e-12, atol=0)


def test_sidechain_highpass_ignores_the_bass():
    n = np.arange(FS)
    bass = 0.8 * np.sin(2 * np.pi * 40 * n / FS)
    x = np.stack([bass, bass])
    _, plain = compressor.compress(x, FS, -24.0, 4.0)
    _, filtered = compressor.compress(x, FS, -24.0, 4.0, sidechain_hz=150.0)
    assert plain[-1] > 10.0
    assert filtered[-1] < plain[-1] - 8.0


def test_highpass_is_butterworth():
    b0, b1, b2, a1, a2 = compressor.highpass(100.0, FS)
    for f, want_db in [(100.0, -3.0103), (10.0, -40.0)]:
        z = np.exp(-2j * np.pi * f / FS)
        h = (b0 + b1 * z + b2 * z * z) / (1 + a1 * z + a2 * z * z)
        assert db(abs(h)) == pytest.approx(want_db, abs=0.05)


def test_non_finite_frames_are_muted_and_the_detectors_hold():
    x = program(seconds=1)
    x[0, 1000] = np.nan
    x[1, 2000] = np.inf
    y, r = compressor.compress(x, FS, -24.0, 4.0)
    assert np.all(np.isfinite(y))
    assert np.all(y[:, 1000] == 0) and np.all(y[:, 2000] == 0)
    assert r[1000] == r[999] and r[2000] == r[1999]
