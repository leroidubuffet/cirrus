import numpy as np

from cirrus_ref import signals


def test_sine_peak_and_shape():
    x = signals.sine(1000.0, -6.0, 48000, 0.1, channels=2)
    assert x.shape == (2, 4800)
    assert x.dtype == np.float32
    assert np.isclose(np.max(np.abs(x)), signals.db_to_gain(-6.0), rtol=1e-4)
    assert np.array_equal(x[0], x[1])


def test_noise_rms_and_determinism():
    a = signals.white_noise(-12.0, 48000, 0.5, seed=7)
    b = signals.white_noise(-12.0, 48000, 0.5, seed=7)
    assert np.array_equal(a, b)
    rms = np.sqrt(np.mean(a.astype(np.float64) ** 2, axis=1))
    assert np.allclose(rms, signals.db_to_gain(-12.0), rtol=1e-5)
    assert not np.array_equal(a[0], a[1])
