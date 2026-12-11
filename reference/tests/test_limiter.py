import numpy as np
import pytest

from cirrus_ref import limiter, signals

FS = 48000
CEILING = 10 ** (-1 / 20)


def hot_program(fs=FS, seconds=4):
    return signals.program(fs)[:, : fs * seconds].astype(np.float64) * 4.0


def recovery_ms(sig, threshold_db, **kw):
    _, g = limiter.limit(sig[np.newaxis, :], FS, -1.0, **kw)
    gd = 20 * np.log10(g)
    end = np.where(np.abs(sig) > 0.9)[0].max() + limiter.lookahead_samples(5, FS)
    after = np.where(gd[end:] > threshold_db)[0]
    return after[0] / FS * 1000 if len(after) else np.inf


def burst():
    x = np.full(FS * 4, 0.1)
    x[FS:FS + 48] = 2.0
    return x


def sustained():
    x = np.full(FS * 6, 0.1)
    x[FS:FS + FS // 2] = 2.0 * np.sign(np.sin(np.arange(FS // 2) * 0.3) + 1e-9)
    return x


@pytest.mark.parametrize("lookahead_ms", [0.0, 1.0, 2.5, 5.0])
@pytest.mark.parametrize("release_ms", [5.0, 40.0, 500.0])
def test_ceiling_holds(lookahead_ms, release_ms):
    kw = {"max_lookahead_ms": 0.0} if lookahead_ms == 0.0 else {}
    y, _ = limiter.limit(hot_program(seconds=2), FS, -1.0, lookahead_ms, release_ms, **kw)
    assert np.max(np.abs(y)) <= CEILING


def test_ceiling_holds_on_extreme_noise():
    rng = np.random.default_rng(3)
    x = rng.normal(0, 1, (2, 40000)) * np.repeat(10.0 ** rng.uniform(-3, 3, 400), 100)
    y, _ = limiter.limit(x, 44100, -0.3)
    assert np.max(np.abs(y)) <= 10 ** (-0.3 / 20)


def test_below_the_ceiling_it_is_a_pure_delay():
    x = hot_program(seconds=1) * 0.2   # peak about -2 dBFS ... keep under the ceiling
    x *= 0.8 / np.max(np.abs(x))
    y, g = limiter.limit(x, FS)
    d = limiter.lookahead_samples(5, FS)
    assert np.all(g == 1.0)
    assert np.array_equal(y[:, d:], x[:, :-d])


@pytest.mark.parametrize("lookahead_ms", [1.0, 3.0, 5.0])
def test_latency_does_not_depend_on_lookahead(lookahead_ms):
    x = np.zeros((1, 2000))
    x[0, 100] = 0.5
    y, _ = limiter.limit(x, FS, -1.0, lookahead_ms)
    assert np.argmax(np.abs(y[0])) == 100 + 240


def test_lookahead_is_clamped_to_the_prepared_maximum():
    x = hot_program(seconds=1)
    a, _ = limiter.limit(x, FS, -1.0, 9.0)
    b, _ = limiter.limit(x, FS, -1.0, 5.0)
    assert np.array_equal(a, b)


def test_gain_is_down_before_the_peak_arrives():
    x = np.full((1, 4000), 0.1)
    x[0, 2000] = 2.0
    y, g = limiter.limit(x, FS)
    d = limiter.lookahead_samples(5, FS)
    assert g[2000 + d] <= CEILING / 2.0
    assert np.all(np.diff(g[2000 : 2000 + d]) <= 1e-15)   # a smooth ramp down, no step


def test_release_adapts_to_how_long_the_overload_lasted():
    fast = recovery_ms(burst(), -0.1)
    slow = recovery_ms(sustained(), -0.1)
    assert fast < 300
    assert slow > 1000
    # With the slow stage off, recovery from sustained overload is quick again.
    assert recovery_ms(sustained(), -0.1, adaptive=0.0) < 300


def test_non_finite_input_is_muted_and_does_not_break_the_limiter():
    x = hot_program(seconds=1)
    x[0, 1000] = np.nan
    x[1, 2000] = np.inf
    y, _ = limiter.limit(x, FS)
    assert np.all(np.isfinite(y))
    assert np.max(np.abs(y)) <= CEILING


def test_box_lengths_cover_the_lookahead():
    for la in range(0, 300):
        b1, b2 = limiter.box_lengths(la)
        assert b1 >= 1 and b2 >= 1 and b1 + b2 == la + 2
