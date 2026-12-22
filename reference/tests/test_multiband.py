import math

import numpy as np
import pytest
from scipy import signal as sps

from cirrus_ref import compressor, multiband, signals

FS = 48000
NEUTRAL = {"ratio": 1.0}


def program(seconds=1):
    return signals.program(FS)[:, : FS * seconds].astype(np.float64)


def response(coeffs, freqs):
    b0, b1, b2, a1, a2 = coeffs
    return sps.freqz([b0, b1, b2], [1.0, a1, a2], worN=freqs, fs=FS)[1]


@pytest.mark.parametrize("f", [40.0, 1000.0, 12000.0])
def test_lr4_pair_sums_to_the_allpass(f):
    w = np.geomspace(10, 23900, 800)
    lp, hp, ap = (response(multiband.biquad(k, f, FS), w) for k in ("lowpass", "highpass", "allpass"))
    assert np.max(np.abs(lp ** 2 + hp ** 2 - ap)) < 1e-10
    assert np.allclose(np.abs(ap), 1.0, atol=1e-12)
    # Each side is -6 dB at the crossover.
    at = np.array([f])
    assert 20 * np.log10(abs(response(multiband.biquad("lowpass", f, FS), at)[0] ** 2)) == pytest.approx(-6.0206, abs=1e-3)


@pytest.mark.parametrize("crossovers", [[], [200.0], [120.0, 2500.0], [80.0, 600.0, 5000.0]])
def test_bands_sum_to_the_allpass_chain(crossovers):
    x = program()
    bands = multiband.split(x, FS, crossovers)
    assert len(bands) == len(crossovers) + 1
    assert np.max(np.abs(sum(bands) - multiband.allpass_chain(x, FS, crossovers))) < 1e-12


def test_sum_is_flat():
    impulse = np.zeros((1, 1 << 16))
    impulse[0, 0] = 1.0
    y = sum(multiband.split(impulse, FS, [80.0, 600.0, 5000.0]))
    mag = np.abs(np.fft.rfft(y[0]))
    assert np.max(np.abs(20 * np.log10(mag))) < 1e-6


def test_bands_hold_their_frequencies():
    n = np.arange(FS)
    for f, band in [(50.0, 0), (1000.0, 1), (10000.0, 2)]:
        x = np.sin(2 * np.pi * f * n / FS)[np.newaxis, :]
        parts = multiband.split(x, FS, [150.0, 2500.0])
        power = [np.mean(p[0, FS // 2:] ** 2) for p in parts]
        assert np.argmax(power) == band
        others = [p for i, p in enumerate(power) if i != band]
        assert 10 * np.log10(max(others) / power[band]) < -20.0


def test_neutral_bands_return_the_allpassed_input():
    x = program()
    y, r = multiband.compress(x, FS, [150.0, 2500.0], [NEUTRAL] * 3)
    assert np.max(np.abs(y - multiband.allpass_chain(x, FS, [150.0, 2500.0]))) < 1e-12
    assert all(np.all(band == 0.0) for band in r)


def test_one_band_is_the_wideband_compressor():
    x = program()
    kw = {"threshold_db": -24.0, "ratio": 4.0}
    y, _ = multiband.compress(x, FS, [], [kw])
    assert np.array_equal(y, compressor.compress(x, FS, **kw)[0])


def test_only_the_compressed_band_changes():
    n = np.arange(2 * FS)
    low = 0.5 * np.sin(2 * np.pi * 60 * n / FS)
    high = 0.5 * np.sin(2 * np.pi * 6000 * n / FS)
    x = np.stack([low + high, low + high])
    squash = {"threshold_db": -30.0, "ratio": 8.0}
    y, r = multiband.compress(x, FS, [150.0, 2500.0], [squash, NEUTRAL, NEUTRAL])
    assert r[0][-1] > 10.0 and np.all(r[2] == 0.0)
    spec_in = np.abs(np.fft.rfft(x[0, FS:]))
    spec_out = np.abs(np.fft.rfft(y[0, FS:]))
    k60, k6k = 60, 6000   # 1 s analysed: 1 Hz bins
    assert 20 * np.log10(spec_out[k60] / spec_in[k60]) < -10.0
    assert 20 * np.log10(spec_out[k6k] / spec_in[k6k]) == pytest.approx(0.0, abs=0.01)


def test_non_finite_frames_are_muted_and_do_not_stick():
    x = program()
    x[0, 1000] = np.nan
    x[1, 2000] = np.inf
    y, _ = multiband.compress(x, FS, [150.0, 2500.0], [{"threshold_db": -24.0}] * 3)
    assert np.all(np.isfinite(y))
    assert np.all(y[:, 1000] == 0.0) and np.all(y[:, 2000] == 0.0)
    assert np.max(np.abs(y[:, -1000:])) > 0.01


# ---- Linear phase ----------------------------------------------------------------------

@pytest.mark.parametrize("rate, layout", [(44100, (4096, 512)), (48000, (4096, 512)), (96000, (8192, 1024)),
                                          (192000, (16384, 2048))])
def test_linear_layout_keeps_the_latency_near_110_ms(rate, layout):
    assert multiband.linear_layout(rate) == layout
    d, p = layout
    assert multiband.linear_latency(rate) == d + 2 * p
    assert 0.1 < (d + 2 * p) / rate < 0.12


@pytest.mark.parametrize("f, floor_db", [(20.0, -65.0), (40.0, -120.0), (150.0, -120.0), (2500.0, -120.0),
                                         (15000.0, -120.0)])
def test_linear_kernel_is_symmetric_with_the_lr4_magnitude(f, floor_db):
    d, _ = multiband.linear_layout(FS)
    h = multiband.linear_kernel(f, FS, d)
    assert len(h) == 2 * d + 1 and np.array_equal(h, h[::-1])
    assert np.sum(h) == pytest.approx(1.0, abs=1e-14)
    n = 1 << 18
    zero_phase = np.real(np.fft.rfft(np.roll(np.pad(h, (0, n - len(h))), -d)))
    w = np.fft.rfftfreq(n, 1 / FS)
    lp = np.abs(response(multiband.biquad("lowpass", f, FS), w)) ** 2
    assert 20 * np.log10(np.max(np.abs(zero_phase - lp))) < floor_db
    # The complement is the LR4 high-pass magnitude.
    hp = np.abs(response(multiband.biquad("highpass", f, FS), w)) ** 2
    assert 20 * np.log10(np.max(np.abs((1 - zero_phase) - hp))) < floor_db


@pytest.mark.parametrize("crossovers", [[], [200.0], [120.0, 2500.0], [80.0, 600.0, 5000.0]])
def test_linear_bands_sum_to_the_delayed_input(crossovers):
    x = program()
    d, _ = multiband.linear_layout(FS)
    bands = multiband.split_linear(x, FS, crossovers)
    assert len(bands) == len(crossovers) + 1
    assert np.max(np.abs(sum(bands)[:, d:] - x[:, :-d])) < 1e-12


def test_linear_bands_hold_their_frequencies():
    n = np.arange(FS)
    for f, band in [(50.0, 0), (1000.0, 1), (10000.0, 2)]:
        x = np.sin(2 * np.pi * f * n / FS)[np.newaxis, :]
        parts = multiband.split_linear(x, FS, [150.0, 2500.0])
        power = [np.mean(p[0, FS // 2:] ** 2) for p in parts]
        others = [p for i, p in enumerate(power) if i != band]
        assert 10 * np.log10(max(others) / power[band]) < -20.0


def test_linear_neutral_bands_return_the_input_delayed_by_the_latency():
    x = program()
    latency = multiband.linear_latency(FS)
    y, _ = multiband.compress(x, FS, [150.0, 2500.0], [NEUTRAL] * 3, phase="linear")
    assert np.max(np.abs(y[:, latency:] - x[:, :-latency])) < 1e-12
    assert np.max(np.abs(y[:, :latency])) < 1e-12


def test_linear_non_finite_frames_are_muted_at_the_output():
    x = program()
    x[0, 1000] = np.nan
    latency = multiband.linear_latency(FS)
    y, _ = multiband.compress(x, FS, [150.0, 2500.0], [{"threshold_db": -24.0}] * 3, phase="linear")
    assert np.all(np.isfinite(y))
    assert np.all(y[:, 1000 + latency] == 0.0)
