#include "cirrus/core/Fft.h"

#include <cmath>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace cirrus::core
{
void Fft::prepare (int size)
{
    if (size < 2 || (size & (size - 1)) != 0)
        throw std::invalid_argument ("Fft: size must be a power of two");
    size_ = size;
    int bits = 0;
    while ((1 << bits) < size)
        ++bits;
    bitReverse_.assign ((std::size_t) size, 0);
    for (int i = 0; i < size; ++i)
    {
        int r = 0;
        for (int b = 0; b < bits; ++b)
            r |= ((i >> b) & 1) << (bits - 1 - b);
        bitReverse_[(std::size_t) i] = r;
    }
    twiddles_.resize ((std::size_t) size / 2);
    for (int k = 0; k < size / 2; ++k)
        twiddles_[(std::size_t) k] = std::polar (1.0, -2.0 * std::numbers::pi * k / size);
}

void Fft::transform (std::complex<double>* data, bool inverse) const noexcept
{
    const int n = size_;
    for (int i = 0; i < n; ++i)
    {
        const int r = bitReverse_[(std::size_t) i];
        if (r > i)
            std::swap (data[i], data[r]);
    }
    for (int length = 2; length <= n; length <<= 1)
    {
        const int half = length / 2, step = n / length;
        for (int start = 0; start < n; start += length)
            for (int k = 0; k < half; ++k)
            {
                const auto w = twiddles_[(std::size_t) (k * step)];
                const double wr = w.real(), wi = inverse ? -w.imag() : w.imag();
                const auto a = data[start + k];
                const auto c = data[start + k + half];
                // Written out: std::complex multiplication checks for NaN and infinity, which is slow.
                const std::complex<double> b { c.real() * wr - c.imag() * wi, c.real() * wi + c.imag() * wr };
                data[start + k] = a + b;
                data[start + k + half] = a - b;
            }
    }
}
} // namespace cirrus::core
