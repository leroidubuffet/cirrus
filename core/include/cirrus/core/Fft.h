#pragma once

#include "cirrus/core/Realtime.h"

#include <complex>
#include <vector>

namespace cirrus::core
{
/** In-place radix-2 complex FFT, double precision. prepare() allocates the tables; the
    transforms allocate nothing. forward() computes X[k] = sum x[n] e^(-2 pi i k n / N);
    inverse() the same with e^(+...), unscaled (divide by N yourself). */
class Fft
{
public:
    /** size must be a power of two, 2 or more. Throws std::invalid_argument otherwise. */
    void prepare (int size);
    int size() const noexcept { return size_; }

    void forward (std::complex<double>* data) const noexcept CIRRUS_NONBLOCKING { transform (data, false); }
    void inverse (std::complex<double>* data) const noexcept CIRRUS_NONBLOCKING { transform (data, true); }

private:
    void transform (std::complex<double>* data, bool inverse) const noexcept CIRRUS_NONBLOCKING;

    int size_ = 0;
    std::vector<int> bitReverse_;
    std::vector<std::complex<double>> twiddles_;  // e^(-2 pi i k / N), k < N / 2
};
} // namespace cirrus::core
