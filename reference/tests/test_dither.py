import numpy as np
import pytest

from cirrus_ref import dither

FS = 44100
LSB16 = 2.0 ** -15


def spectrum_db(y, fs=FS):
    w = np.hanning(len(y))
    return np.fft.rfftfreq(len(y), 1 / fs), 20 * np.log10(np.abs(np.fft.rfft(y * w)) / (np.sum(w) / 2) + 1e-300)


def test_tpdf_is_triangular_over_one_lsb():
    d = dither.tpdf(1, 200000)
    assert d.min() > -1.0 and d.max() < 1.0
    assert d.mean() == pytest.approx(0.0, abs=0.01)
    assert d.var() == pytest.approx(1 / 6, rel=0.02)
    hist, edges = np.histogram(d, bins=20, range=(-1, 1), density=True)
    centres = (edges[:-1] + edges[1:]) / 2
    assert np.allclose(hist, 1 - np.abs(centres), atol=0.03)


@pytest.mark.parametrize("offset", [0.0, 0.1, 0.25, 0.5, 0.73, 0.9])
def test_error_is_independent_of_the_signal(offset):
    # TPDF: mean error 0 and error power 1/4 LSB^2 whatever the input (no distortion, no noise modulation).
    x = np.full((1, 100000), 0.1 + offset * LSB16)
    e = (dither.reduce(x, FS, 16) - x) / LSB16
    assert e.mean() == pytest.approx(0.0, abs=0.01)
    assert e.var() == pytest.approx(0.25, rel=0.03)


def test_a_tone_below_one_lsb_survives_without_harmonics():
    n = np.arange(FS)
    x = (10 ** (-100 / 20) * np.sin(2 * np.pi * 1000 * n / FS))[np.newaxis, :]
    f, s = spectrum_db(dither.reduce(x, FS, 16)[0])
    assert s[1000] == pytest.approx(-100.0, abs=0.5)
    floor = np.median(s)
    for h in (2000, 3000, 5000):
        assert s[h] < floor + 10
    # Without dither, rounding turns the same tone into silence.
    assert np.all(dither.reduce(x, FS, 16, dither=False) == 0.0)


def test_undithered_rounding_does_distort():
    n = np.arange(FS)
    x = (3 * LSB16 * np.sin(2 * np.pi * 1000 * n / FS))[np.newaxis, :]
    _, s = spectrum_db(dither.reduce(x, FS, 16, dither=False)[0])
    _, sd = spectrum_db(dither.reduce(x, FS, 16)[0])
    harmonics = [k * 1000 for k in range(2, 20)]
    assert max(s[h] for h in harmonics) > max(sd[h] for h in harmonics) + 20


def test_output_is_on_the_grid_and_in_range():
    rng = np.random.default_rng(1)
    x = rng.uniform(-1.2, 1.2, (2, 20000))
    for bits in (16, 24):
        for shaped in (False, True):
            y = dither.reduce(x, FS, bits, shaped)
            q = y * 2 ** (bits - 1)
            assert np.array_equal(q, np.round(q))
            assert q.min() >= -(2 ** (bits - 1)) and q.max() <= 2 ** (bits - 1) - 1


@pytest.mark.parametrize("fs, band, gain_db", [(44100, (1000, 5000), -15.0), (48000, (1000, 5000), -15.0),
                                               (96000, (20, 10000), -12.0)])
def test_noise_shaping_moves_noise_out_of_the_sensitive_band(fs, band, gain_db):
    flat = dither.reduce(np.zeros((1, fs)), fs, 16)[0]
    shaped = dither.reduce(np.zeros((1, fs)), fs, 16, shaped=True)[0]
    f = np.fft.rfftfreq(fs, 1 / fs)
    sel = (f >= band[0]) & (f < band[1])
    p = lambda y: 10 * np.log10(np.mean(np.abs(np.fft.rfft(y))[sel] ** 2))  # noqa: E731
    assert p(shaped) - p(flat) < gain_db


def test_shaping_filters():
    assert dither.shaping_filter(44100) == dither.LIPSHITZ
    assert dither.shaping_filter(48000) == dither.LIPSHITZ
    assert dither.shaping_filter(88200) == dither.SECOND_ORDER


def test_shaped_error_stays_bounded_on_clipped_input():
    x = np.full((1, 20000), 1.5)
    x[0, ::7] = -1.5
    y = dither.reduce(x, FS, 16, shaped=True)
    assert np.all(np.abs(y) <= 1.0)
    later = dither.reduce(np.concatenate([x, np.zeros((1, 20000))], axis=1), FS, 16, shaped=True)[0, 22000:]
    assert np.max(np.abs(later)) < 64 * LSB16   # the feedback settles once the clipping stops


@pytest.mark.parametrize("fmt, on", [("pcm16", True), ("pcm24", True), ("float32", False), ("aac", False),
                                     ("opus", False), ("vorbis", False)])
def test_dither_applies_only_to_integer_pcm(fmt, on):
    assert dither.applies(fmt) is on
