import numpy as np
import pytest

from cirrus_ref import limiter, loudness, oversampling, stress, true_peak

CEILING = 10 ** (-1 / 20)


@pytest.mark.parametrize("block_factor", [1, 2, 4])
def test_in_block_kernel_is_a_nyquist_interpolator(block_factor):
    g = true_peak.in_block_kernel(block_factor)
    c = (len(g) - 1) // 2
    assert g[c] == pytest.approx(1.0)
    assert np.all(np.abs(g[c % 2::2][np.arange(len(g[c % 2::2])) != c // 2]) < 1e-15)


def test_meter_kernel_contains_the_4x_meter():
    g8, g4 = true_peak.meter_kernel(), loudness.true_peak_kernel(4)
    assert np.allclose(g8[::2], g4, atol=1e-15)


def test_detector_finds_the_peak_between_samples():
    n = np.arange(4000)
    x = np.stack([np.sin(2 * np.pi * 0.25 * n + np.pi / 4)])   # samples at 0.707, true peak 1
    p = true_peak.interpolated_peaks(x, true_peak.meter_kernel(), 8)
    assert p[500:-500].max() == pytest.approx(1.0, abs=1e-4)
    assert np.max(np.abs(x)) == pytest.approx(np.sqrt(0.5))


def test_detector_delay_matches_its_kernel():
    assert true_peak.delay(true_peak.meter_kernel(), 8) == 24
    assert true_peak.delay(true_peak.in_block_kernel(4), 2) == (len(true_peak.in_block_kernel(4)) + 1) // 4


@pytest.mark.parametrize("rate, expected", [(44100, 379), (48000, 402), (96000, 684)])
def test_latency(rate, expected):
    assert true_peak.latency(rate) == expected


def test_below_the_ceiling_it_is_a_pure_delay():
    rate = 48000
    n = np.arange(rate)
    x = np.stack([0.5 * np.sin(2 * np.pi * 1000 * n / rate), 0.3 * np.sin(2 * np.pi * 5000 * n / rate)])
    y = true_peak.limit(x, rate)
    d = true_peak.latency(rate)
    assert np.max(np.abs(y[:, d + 2000:] - x[:, 2000:-d])) < 1e-5


def _readings(y, rate):
    four = 10 ** (loudness.measure(y, rate).true_peak / 20)
    eight = true_peak.interpolated_peaks(y, true_peak.meter_kernel(), 8).max()
    return four, eight


@pytest.mark.parametrize("name", list(stress.SIGNALS))
def test_ceiling_holds_on_the_stress_signals_at_48k(name):
    y = true_peak.limit(stress.make(name, 48000), 48000)
    four, eight = _readings(y, 48000)
    assert four <= CEILING
    assert eight <= CEILING


@pytest.mark.parametrize("rate", [44100, 96000])
@pytest.mark.parametrize("name", ["sine 20 kHz", "quarter-rate pattern", "clipped noise", "white noise, 12 dB RMS"])
def test_ceiling_holds_at_other_rates(rate, name):
    y = true_peak.limit(stress.make(name, rate), rate)
    four, eight = _readings(y, rate)
    assert four <= CEILING
    assert eight <= CEILING


def _safety_only(x, rate):
    return true_peak.limit_with_detector(x, rate, true_peak.meter_kernel(), 8, -1.0 - true_peak.SAFETY_MARGIN_DB,
                                         true_peak.SAFETY_LOOKAHEAD_MS, true_peak.SAFETY_RELEASE_MS, 0.0,
                                         true_peak.SAFETY_LOOKAHEAD_MS)


def _main_stage_only(x, rate):
    b = oversampling.factor_for(rate)
    block = oversampling.Oversampler(rate, "linear", true_peak.main_latency(rate))
    u = true_peak.limit_with_detector(block.up(x), rate * b, true_peak.in_block_kernel(b), 2, -1.0, 5.0, 40.0, 1.0,
                                      limiter.MAX_LOOKAHEAD_MS)
    return block.down(u)


@pytest.mark.parametrize("name", list(stress.SIGNALS))
def test_safety_stage_removes_an_overload_of_up_to_half_a_db_exactly(name):
    # Its role in the chain: the main stage's output, here pushed 0.5 dB over the ceiling
    # (several times more than the main stage leaves on any stress signal).
    x = _main_stage_only(stress.make(name, 48000), 48000) * 10 ** (0.5 / 20)
    assert _readings(x, 48000)[0] > CEILING
    four, eight = _readings(_safety_only(x, 48000), 48000)
    assert four <= CEILING
    assert eight <= CEILING


@pytest.mark.parametrize("name", list(stress.SIGNALS))
def test_safety_stage_alone_on_raw_stress_signals_is_within_0_01_db(name):
    # Removing 3 to 25 dB on its own, its gain ramps move interpolated points by up to
    # about 0.005 dB (documented); in the chain it never has to remove that much.
    four, eight = _readings(_safety_only(stress.make(name, 48000), 48000), 48000)
    assert max(four, eight) <= CEILING * 10 ** (0.01 / 20)
