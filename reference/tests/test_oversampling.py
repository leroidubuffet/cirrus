import math

import numpy as np
import pytest
from scipy.signal import freqz

from cirrus_ref import oversampling as O


def response_db(h, f):
    _, H = freqz(h, worN=2 * np.pi * f)
    return 20 * np.log10(np.abs(H) + 1e-300)


def iir_response_db(coefs, f):
    w = 2 * np.pi * f
    z2 = np.exp(-2j * w)

    def path(cs):
        H = np.ones_like(z2)
        for c in cs:
            H *= (c + z2) / (1 + c * z2)
        return H

    H = 0.5 * (path(coefs[0::2]) + path(coefs[1::2]) * np.exp(-1j * w))
    return 20 * np.log10(np.abs(H) + 1e-300)


@pytest.mark.parametrize("fs, factor", [(44100, 4), (48000, 4), (88200, 2), (96000, 2), (176400, 1), (192000, 1)])
def test_factor_follows_adr_0001(fs, factor):
    assert O.factor_for(fs) == factor


@pytest.mark.parametrize("stage", [1, 2])
def test_fir_stages_meet_spec(stage):
    tr = O.stage_transition(stage)
    h = O.fir_halfband(tr)
    f = np.linspace(0, 0.5, 40001)
    db = response_db(h, f)
    assert np.max(db[f >= 0.25 + tr]) <= -120.0
    assert np.max(np.abs(db[f <= 0.25 - tr])) < 1e-4
    assert len(h) % 4 == 3
    centre = (len(h) - 1) // 2
    assert np.allclose(h[centre % 2::2][np.arange(len(h))[centre % 2::2] != centre], 0.0, atol=1e-15)


@pytest.mark.parametrize("stage", [1, 2])
def test_iir_stages_meet_spec(stage):
    tr = O.stage_transition(stage)
    coefs = O.iir_halfband(tr)
    f = np.linspace(0, 0.5, 40001)
    db = iir_response_db(coefs, f)
    assert np.max(db[f >= 0.25 + tr]) <= -120.0
    assert np.max(np.abs(db[f <= 0.25 - tr])) < 1e-6
    assert all(0.0 < c < 1.0 for c in coefs)


def two_tones(fs, n=8192):
    t = np.arange(n) / fs
    return np.stack([0.5 * np.sin(2 * np.pi * 1000 * t) + 0.3 * np.sin(2 * np.pi * 15000 * t)])


@pytest.mark.parametrize("fs, latency", [(44100, 89), (48000, 89), (96000, 81), (192000, 0)])
def test_linear_round_trip_is_a_pure_delay_of_the_reported_latency(fs, latency):
    o = O.Oversampler(fs, "linear")
    assert o.latency == latency
    x = two_tones(fs)
    y = o.down(o.up(x))
    settle = 2000
    err = y[0, latency + settle:] - x[0, settle:x.shape[1] - latency]
    assert 20 * math.log10(np.max(np.abs(err)) + 1e-300) < -110.0


@pytest.mark.parametrize("fs", [44100, 48000, 96000])
def test_iir_round_trip_keeps_level_and_reports_no_latency(fs):
    o = O.Oversampler(fs, "iir")
    assert o.latency == 0
    x = two_tones(fs)
    y = o.down(o.up(x))
    gain = np.sqrt(np.mean(y[0, 2000:] ** 2) / np.mean(x[0, 2000:] ** 2))
    assert abs(20 * math.log10(gain)) < 0.001


@pytest.mark.parametrize("mode", ["linear", "iir"])
def test_upsampling_suppresses_images(mode):
    fs = 48000
    o = O.Oversampler(fs, mode)
    n = 1 << 14
    x = np.stack([0.5 * np.sin(2 * np.pi * 9000 * np.arange(n) / fs)])
    y = o.up(x)[0, 4096:]
    spectrum = np.abs(np.fft.rfft(y * np.blackman(len(y))))
    freqs = np.fft.rfftfreq(len(y), 1 / (fs * o.factor))
    tone = spectrum[np.argmin(np.abs(freqs - 9000))]
    images = spectrum[freqs > 0.55 * fs]
    assert 20 * np.log10(np.max(images) / tone) < -110.0
