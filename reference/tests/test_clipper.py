import numpy as np
import pytest
from scipy.integrate import quad
from scipy.signal import freqz

from cirrus_ref import aliasing, clipper, oversampling


@pytest.mark.parametrize("knee", [0.0, 0.25, 0.5, 1.0])
def test_antiderivative_matches_the_integral(knee):
    s = clipper.Shape(0.8, knee)
    for x in (0.1, 0.5, 0.75, 0.9, 1.3, 2.5, -0.6, -1.7):
        exact, _ = quad(lambda t: float(s.f(np.array([t]))[0]), 0.0, x, limit=200)
        assert s.F(np.array([x]))[0] == pytest.approx(exact, abs=1e-9)


@pytest.mark.parametrize("knee", [0.0, 0.5, 1.0])
def test_shape_is_continuous_odd_and_bounded(knee):
    s = clipper.Shape(0.7, knee)
    x = np.linspace(-3, 3, 60001)
    y = s.f(x)
    assert np.max(np.abs(np.diff(y))) < 2 * (x[1] - x[0])
    assert np.allclose(s.f(-x), -y)
    assert np.max(np.abs(y)) <= 0.7
    assert s.f(np.array([0.7 * (1 - knee) * 0.99]))[0] == pytest.approx(0.7 * (1 - knee) * 0.99)


def test_output_never_exceeds_the_ceiling():
    rng = np.random.default_rng(1)
    x = rng.normal(0, 3, (2, 50000))
    for knee in (0.0, 0.5):
        y = clipper.clip(x, -1.0, knee, 6.0)
        assert np.max(np.abs(y)) <= 10 ** (-1 / 20)


def test_compensation_flattens_adaa_droop_to_20k_at_176k4():
    f = np.linspace(0, 20000 / 176400, 2000)
    _, h = freqz(clipper.COMPENSATION, worN=2 * np.pi * f)
    h *= (1 + np.exp(-2j * np.pi * f)) / 2
    assert np.max(np.abs(20 * np.log10(np.abs(h)))) < 0.001
    assert np.allclose(clipper.COMPENSATION, clipper.COMPENSATION[::-1])
    assert np.sum(clipper.COMPENSATION) == pytest.approx(1.0, abs=1e-8)


def test_below_the_knee_the_clipper_is_a_pure_delay():
    rng = np.random.default_rng(2)
    n = np.arange(20000)
    x = (0.3 * np.sin(2 * np.pi * 0.01 * n) + 0.2 * np.sin(2 * np.pi * 0.07 * n))[np.newaxis, :]
    y = clipper.clip(x, -1.0, 0.0)
    d = clipper.LATENCY_OVERSAMPLED
    assert np.max(np.abs(y[0, 100 + d:] - x[0, 100:-d])) < 2e-3   # the passband edge at 0.07 is inside 0.001 dB


def test_inner_latency_keeps_the_block_whole():
    o = oversampling.Oversampler(48000, "linear", clipper.LATENCY_OVERSAMPLED)
    assert o.latency == 90
    assert oversampling.Oversampler(96000, "linear", clipper.LATENCY_OVERSAMPLED).latency == 83
    assert oversampling.Oversampler(192000, "iir", clipper.LATENCY_OVERSAMPLED).latency == 3


def _in_block(knee, adaa=True):
    def run(x):
        o = oversampling.Oversampler(48000, "linear", clipper.LATENCY_OVERSAMPLED)
        u = o.up(x)
        c = 10 ** (-1 / 20)
        return o.down(clipper.clip(u, -1.0, knee) if adaa else np.clip(u, -c, c))
    return run


@pytest.mark.parametrize("freq, limit_db", [(1000, -100), (5000, -80), (9000, -70)])
def test_aliasing_with_7_db_of_hard_clipping(freq, limit_db):
    assert aliasing.measure(_in_block(0.0), freq, 2.0) < limit_db


def test_adaa_beats_oversampling_alone_by_20_db_at_5k():
    with_adaa = aliasing.measure(_in_block(0.0), 5000, 2.0)
    without = aliasing.measure(_in_block(0.0, adaa=False), 5000, 2.0)
    assert with_adaa < without - 20
