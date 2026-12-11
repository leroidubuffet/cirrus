#include "cirrus/codec/Resampler.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace cirrus::codec
{
namespace
{
    constexpr double attenuationDb = 110.0;

    double besselI0 (double x)
    {
        double sum = 1.0, term = 1.0;
        const double q = x * x / 4.0;
        for (int k = 1; k < 500; ++k)
        {
            term *= q / (double (k) * double (k));
            sum += term;
            if (term < sum * 1e-17)
                break;
        }
        return sum;
    }
} // namespace

std::vector<float> resample (const std::vector<float>& x, int fromRate, int toRate)
{
    if (fromRate <= 0 || toRate <= 0)
        throw std::invalid_argument ("resample: rates must be positive");
    if (fromRate == toRate)
        return x;

    const int g = std::gcd (fromRate, toRate);
    const long long up = toRate / g, down = fromRate / g;  // output time m is input time m * down / up

    // Transition band from the passband edge to the lower Nyquist, in cycles per input sample.
    const double lowerNyquist = 0.5 * std::min (fromRate, toRate);
    const double passEdge = std::min (20000.0, 0.9 * lowerNyquist);
    const double cutoff = 0.5 * (passEdge + lowerNyquist) / fromRate;          // centre of the transition
    const double transition = (lowerNyquist - passEdge) / fromRate;            // full width
    const double beta = 0.1102 * (attenuationDb - 8.7);
    const int half = (int) std::ceil ((attenuationDb - 8.0) / (2.285 * 2.0 * std::numbers::pi * transition) / 2.0) + 1;
    const double i0Beta = besselI0 (beta);

    // Table: for each output phase p (0 .. up - 1), taps for input offsets j = -half .. half.
    const int width = 2 * half + 1;
    std::vector<double> table ((std::size_t) (up * width));
    for (long long p = 0; p < up; ++p)
    {
        const double frac = (double) p / (double) up;
        for (int j = -half; j <= half; ++j)
        {
            const double t = frac + j;  // distance from the output instant back to input sample n0 - j
            const double r = t / (half + 1);
            const double w = std::abs (r) >= 1.0 ? 0.0 : besselI0 (beta * std::sqrt (1.0 - r * r)) / i0Beta;
            const double a = 2.0 * cutoff * t;
            const double sinc = a == 0.0 ? 1.0 : std::sin (std::numbers::pi * a) / (std::numbers::pi * a);
            table[(std::size_t) (p * width + (j + half))] = 2.0 * cutoff * sinc * w;
        }
    }

    const auto inFrames = (long long) x.size();
    const auto outFrames = (long long) std::llround ((double) inFrames * (double) up / (double) down);
    std::vector<float> y ((std::size_t) outFrames);
    for (long long m = 0; m < outFrames; ++m)
    {
        const long long pos = m * down;
        const long long n0 = pos / up;
        const long long p = pos - n0 * up;
        const double* taps = table.data() + p * width;
        double acc = 0.0;
        for (int j = -half; j <= half; ++j)
        {
            const long long k = n0 - j;
            if (k >= 0 && k < inFrames)
                acc += taps[j + half] * (double) x[(std::size_t) k];
        }
        y[(std::size_t) m] = (float) acc;
    }
    return y;
}
} // namespace cirrus::codec
