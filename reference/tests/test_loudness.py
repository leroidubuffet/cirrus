"""Tests for the reference meter.

The tone cases are modelled on EBU Tech 3341 and 3342 (1 kHz sine, stereo,
level in dBFS peak) with the tolerances those documents use. The official EBU
test files are run separately by the M0 gate (#16).
"""

import math

import numpy as np
import pytest

from cirrus_ref import loudness, signals

FS = 48000


def tone(segments, fs=FS, freq=1000.0):
    """Stereo sine made of (level_dbfs, seconds) segments, continuous in phase."""
    parts, start = [], 0
    for level, seconds in segments:
        n = round(seconds * fs)
        t = (start + np.arange(n)) / fs
        parts.append(signals.db_to_gain(level) * np.sin(2 * np.pi * freq * t))
        start += n
    x = np.concatenate(parts)
    return np.stack([x, x])


def test_k_weighting_matches_bs1770_at_48k():
    (b1, a1), (b2, a2) = loudness.k_weighting(48000)
    assert np.allclose(b1, [1.53512485958697, -2.69169618940638, 1.19839281085285], atol=1e-12)
    assert np.allclose(a1, [1.0, -1.69065929318241, 0.73248077421585], atol=1e-12)
    assert np.allclose(b2, [1.0, -2.0, 1.0])
    assert np.allclose(a2, [1.0, -1.99004745483398, 0.99007225036621], atol=1e-12)


@pytest.mark.parametrize("level", [-23.0, -33.0])
def test_steady_tone_reads_its_level(level):
    m = loudness.measure(tone([(level, 20)]), FS)
    for value in (m.momentary[-1], m.short_term[-1], m.integrated):
        assert value == pytest.approx(level, abs=0.1)


@pytest.mark.parametrize("segments", [
    [(-36, 10), (-23, 60), (-36, 10)],
    [(-72, 10), (-36, 10), (-23, 60), (-36, 10), (-72, 10)],
])
def test_gating_ignores_quiet_passages(segments):
    assert loudness.measure(tone(segments), FS).integrated == pytest.approx(-23.0, abs=0.1)


@pytest.mark.parametrize("segments, expected", [
    ([(-20, 20), (-30, 20)], 10.0),
    ([(-20, 20), (-15, 20)], 5.0),
    ([(-40, 20), (-20, 20)], 20.0),
    ([(-50, 20), (-35, 20), (-20, 20), (-35, 20), (-50, 20)], 15.0),
])
def test_loudness_range(segments, expected):
    assert loudness.measure(tone(segments), FS).loudness_range == pytest.approx(expected, abs=1.0)


@pytest.mark.parametrize("fs", [44100, 48000, 96000, 192000])
def test_true_peak_finds_peaks_between_samples(fs):
    # A sine at fs/4 with 45 degree phase peaks exactly halfway between samples:
    # samples sit at -9.03 dBFS while the true peak is -6.02 dBTP.
    n = np.arange(fs)
    x = 0.5 * np.sin(2 * np.pi * 0.25 * n + math.pi / 4)
    fade = round(0.01 * fs)                       # avoid Gibbs ringing at the onset
    x[:fade] *= 0.5 - 0.5 * np.cos(np.pi * np.arange(fade) / fade)
    m = loudness.measure(np.stack([x, x]), fs)
    assert m.sample_peak == pytest.approx(-9.03, abs=0.01)
    expected = -6.02 if loudness.oversampling_factor(fs) > 1 else m.sample_peak
    assert m.true_peak == pytest.approx(expected, abs=0.02)


def test_true_peak_is_never_below_sample_peak():
    x = signals.program(FS)
    m = loudness.measure(x, FS)
    assert m.true_peak >= m.sample_peak


def test_plr_and_psr_are_peak_minus_loudness():
    m = loudness.measure(signals.program(FS), FS)
    assert m.plr == pytest.approx(m.true_peak - m.integrated)
    steady = tone([(-20, 5)])
    s = loudness.measure(steady, FS)
    # A sine's crest factor is 3.01 dB; its K-weighted loudness at 1 kHz is about its peak level.
    assert s.psr[-1] == pytest.approx(0.0, abs=0.1)


def test_channel_weights_scale_power():
    x = tone([(-23, 5)])
    plain = loudness.measure(x, FS).integrated
    weighted = loudness.measure(x, FS, weights=[1.41, 1.41]).integrated
    assert weighted - plain == pytest.approx(10 * math.log10(1.41), abs=1e-9)


def test_short_input_has_no_readings():
    m = loudness.measure(tone([(-20, 0.35)]), FS)
    assert m.integrated == -math.inf
    assert m.loudness_range == 0.0
    assert np.all(np.isneginf(m.momentary))


def test_rejects_rates_not_divisible_into_10ms_hops():
    with pytest.raises(ValueError):
        loudness.measure(np.zeros((2, 1000)), 22050 + 10)


def test_lcg_noise_is_uniform_and_reproducible():
    a = signals.lcg_noise(10000, 1)
    assert np.array_equal(a, signals.lcg_noise(10000, 1))
    assert a.min() >= -1.0 and a.max() < 1.0
    assert abs(float(np.mean(a))) < 0.02
