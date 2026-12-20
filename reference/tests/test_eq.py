import math

import numpy as np
import pytest

from cirrus_ref import eq, signals

FS = 44100


def program(seconds=1, rate=FS):
    return signals.program(rate)[:, : rate * seconds].astype(np.float64)


def rbj(kind, f0, db, q, fs):
    """The bilinear RBJ cookbook section, for comparison."""
    a = 10 ** (db / 40)
    w = 2 * math.pi * f0 / fs
    c, al = math.cos(w), math.sin(w) / (2 * q)
    if kind == "bell":
        b, den = [1 + al * a, -2 * c, 1 - al * a], [1 + al / a, -2 * c, 1 - al / a]
    elif kind == "high_shelf":
        sa = 2 * math.sqrt(a) * al
        b = [a * ((a + 1) + (a - 1) * c + sa), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - sa)]
        den = [(a + 1) - (a - 1) * c + sa, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - sa]
    elif kind == "low_pass":
        b, den = [(1 - c) / 2, 1 - c, (1 - c) / 2], [1 + al, -2 * c, 1 - al]
    else:
        raise ValueError(kind)
    return (b[0] / den[0], b[1] / den[0], b[2] / den[0], den[1] / den[0], den[2] / den[0])


FREQS = np.geomspace(20, 20000, 1500)


# Worst error against the analogue prototype, 20 Hz to 20 kHz at 44.1 kHz (docs/eq.md).
@pytest.mark.parametrize("kind, f0, db, q, matched_max, bilinear_min", [
    ("bell", 1000, 6, 1.0, 0.01, 0.0),
    ("bell", 12000, 6, 0.7, 0.6, 3.0),
    ("bell", 16000, -8, 2.0, 1.1, 4.0),
    ("bell", 18000, 4, 0.5, 0.2, 1.9),
    ("low_pass", 15000, 0, 0.7071, 0.9, 16.0),
    ("low_pass", 19000, 0, 2.0, 1.1, 8.0),
])
def test_matched_sections_follow_the_analogue_curve_far_better_than_bilinear(kind, f0, db, q, matched_max,
                                                                             bilinear_min):
    want = eq.analog_db(kind, f0, db, q, FREQS)
    matched = np.max(np.abs(eq.response_db(eq.design(kind, f0, db, q, FS), FREQS, FS) - want))
    bilinear = np.max(np.abs(eq.response_db(rbj(kind, f0, db, q, FS), FREQS, FS) - want))
    assert matched < matched_max
    assert bilinear > bilinear_min


GRID = [(f0, db, q) for f0 in (20.0, 100.0, 1000.0, 5000.0, 12000.0, 16000.0, 20000.0)
        for db in (-24.0, -12.0, -6.0, 3.0, 12.0, 24.0) for q in (0.1, 0.5, 0.707, 2.0, 4.0, 10.0, 18.0)]


@pytest.mark.parametrize("kind", eq.KINDS)
@pytest.mark.parametrize("rate", [44100, 48000, 96000, 192000])
def test_every_section_is_stable_and_minimum_phase(kind, rate):
    for f0, db, q in GRID:
        c = eq.design(kind, f0, db, q, rate)
        assert np.all(np.abs(np.roots([1.0, c[3], c[4]])) < 1.0), (f0, db, q)
        assert np.all(np.abs(np.roots(c[:3])) <= 1.0 + 1e-6), (f0, db, q)


@pytest.mark.parametrize("kind", ["bell", "low_pass"])
@pytest.mark.parametrize("rate", [44100, 48000, 96000])
def test_matched_sections_are_exact_at_dc_and_nyquist_and_the_centre(kind, rate):
    for f0, db, q in GRID:
        c = eq.design(kind, f0, db, q, rate)
        edges = [1e-9 * rate, rate / 2 * (1 - 1e-12)]
        assert np.allclose(eq.response_db(c, edges, rate), eq.analog_db(kind, f0, db, q, edges), atol=1e-5)
        if f0 <= 5000.0 and q <= 4.0:   # where a second-order section can meet all three points
            assert eq.response_db(c, [f0], rate)[0] == pytest.approx(eq.analog_db(kind, f0, db, q, [f0])[0], abs=1e-5)


def test_high_pass_keeps_its_double_zero_and_matches_the_centre():
    for f0, _, q in GRID:
        c = eq.design("high_pass", f0, 0.0, q, FS)
        assert c[1] == pytest.approx(-2.0 * c[0]) and c[2] == pytest.approx(c[0])
        assert eq.response_db(c, [f0], FS)[0] == pytest.approx(eq.analog_db("high_pass", f0, 0.0, q, [f0])[0], abs=1e-6)


def test_shelves_are_the_bilinear_cookbook_design():
    assert eq.design("high_shelf", 9000.0, 4.0, 0.7, FS) == pytest.approx(rbj("high_shelf", 9000.0, 4.0, 0.7, FS))
    c = eq.design("low_shelf", 120.0, -6.0, 0.7, FS)
    assert eq.response_db(c, [1.0], FS)[0] == pytest.approx(-6.0, abs=1e-3)


def test_a_cut_is_the_inverse_of_the_boost():
    boost, cut = eq.design("bell", 3000.0, 7.0, 2.0, FS), eq.design("bell", 3000.0, -7.0, 2.0, FS)
    f = np.geomspace(20, 20000, 200)
    assert np.allclose(eq.response_db(boost, f, FS), -eq.response_db(cut, f, FS), atol=1e-9)


def test_neutral_bands_are_skipped_bit_for_bit():
    x = program()
    bands = [{"kind": "bell", "freq": 1000.0, "gain_db": 0.0, "q": 1.0},
             {"kind": "high_shelf", "freq": 8000.0, "gain_db": 0.0, "q": 0.7, "placement": "side"},
             {"kind": "high_pass", "freq": 30.0, "q": 0.7, "enabled": False}]
    assert np.array_equal(eq.equalize(x, FS, bands), x)


def test_a_zero_db_section_is_the_identity_to_rounding():
    b0, b1, b2, a1, a2 = eq.design("bell", 3000.0, 0.0, 1.0, FS)
    assert b0 == pytest.approx(1.0, abs=1e-12)
    assert (b1, b2) == pytest.approx((a1, a2), abs=1e-12)


def test_placements_touch_only_their_part_of_the_signal():
    x = program()
    m, s = (x[0] + x[1]) / 2, (x[0] - x[1]) / 2
    band = {"kind": "bell", "freq": 2000.0, "gain_db": 9.0, "q": 0.8}
    for place, unchanged in [("left", lambda y: y[1]), ("right", lambda y: y[0]),
                             ("mid", lambda y: (y[0] - y[1]) / 2), ("side", lambda y: (y[0] + y[1]) / 2)]:
        y = eq.equalize(x, FS, [{**band, "placement": place}])
        ref = {"left": x[1], "right": x[0], "mid": s, "side": m}[place]
        assert np.max(np.abs(unchanged(y) - ref)) < 1e-15, place
        assert np.max(np.abs(y - x)) > 0.01, place


def test_non_finite_frames_are_muted_and_do_not_stick():
    x = program()
    x[0, 1000] = np.nan
    x[1, 2000] = np.inf
    y = eq.equalize(x, FS, [{"kind": "bell", "freq": 2000.0, "gain_db": 6.0, "q": 1.0}])
    assert np.all(np.isfinite(y))
    assert np.all(y[:, 1000] == 0.0) and np.all(y[:, 2000] == 0.0)
    assert np.max(np.abs(y[:, -1000:])) > 0.01


def test_mono_input():
    x = program()[:1]
    band = {"kind": "bell", "freq": 2000.0, "gain_db": 9.0, "q": 0.8}
    stereo = eq.equalize(x, FS, [band])
    assert np.array_equal(eq.equalize(x, FS, [{**band, "placement": "mid"}]), stereo)
    assert np.array_equal(eq.equalize(x, FS, [{**band, "placement": "left"}]), stereo)
    for place in ("right", "side"):
        assert np.array_equal(eq.equalize(x, FS, [{**band, "placement": place}]), x)
