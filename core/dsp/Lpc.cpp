#include "dsp/Lpc.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rv
{
    lpc::Result lpc::analyze (const std::vector<double>& frame, int order)
    {
        std::vector<double> r (static_cast<std::size_t> (order + 1), 0.0);
        for (int lag = 0; lag <= order; ++lag)
        {
            double s = 0.0;
            for (std::size_t i = 0; i + static_cast<std::size_t> (lag) < frame.size(); ++i)
                s += frame[i] * frame[i + static_cast<std::size_t> (lag)];
            r[static_cast<std::size_t> (lag)] = s;
        }
        return fromCorrelation (std::move (r), order);
    }

    lpc::Result lpc::fromCorrelation (std::vector<double> r, int order)
    {
        r[0] *= 1.0001; // a touch of white noise keeps the recursion well conditioned
        r[0] += 1e-12;
        const auto n = static_cast<std::size_t> (order + 1);
        Result out { std::vector<double> (n, 0.0), std::vector<double> (n, 0.0), r[0] };
        auto& a = out.a;
        a[0] = 1.0;
        std::vector<double> prev (n, 0.0);
        for (int i = 1; i <= order; ++i)
        {
            double acc = r[static_cast<std::size_t> (i)];
            for (int j = 1; j < i; ++j)
                acc += a[static_cast<std::size_t> (j)] * r[static_cast<std::size_t> (i - j)];
            const double ki = std::clamp (-acc / out.error, -0.9999, 0.9999);
            out.k[static_cast<std::size_t> (i)] = ki;
            prev = a;
            for (int j = 1; j < i; ++j)
                a[static_cast<std::size_t> (j)] = prev[static_cast<std::size_t> (j)] + ki * prev[static_cast<std::size_t> (i - j)];
            a[static_cast<std::size_t> (i)] = ki;
            out.error *= 1 - ki * ki;
        }
        return out;
    }

    namespace
    {
        constexpr int zeros = 16;
        constexpr int steps = 512;

        /** The windowed sinc at distance [t] (in zero crossings) from the centre. */
        double kernel (double t)
        {
            if (t >= zeros)
                return 0.0;
            const double sinc = t == 0.0 ? 1.0 : std::sin (std::numbers::pi * t) / (std::numbers::pi * t);
            const double w = (t / zeros + 1.0) * 0.5;
            return sinc * (0.42 - 0.5 * std::cos (2 * std::numbers::pi * w) + 0.08 * std::cos (4 * std::numbers::pi * w));
        }

        const std::vector<float>& table()
        {
            static const auto t = [] {
                std::vector<float> out (zeros * steps + 2);
                for (std::size_t i = 0; i < out.size(); ++i)
                    out[i] = static_cast<float> (kernel (static_cast<double> (i) / steps));
                return out;
            }();
            return t;
        }
    }

    std::vector<float> resampler::convert (const std::vector<float>& input, int from, int to)
    {
        if (from == to || input.empty())
            return input;
        const auto& k = table();
        const double ratio = static_cast<double> (to) / from;
        const double cutoff = std::min (1.0, ratio);
        const double half = zeros / cutoff;
        std::vector<float> out (static_cast<std::size_t> (std::ceil (static_cast<double> (input.size()) * ratio)));
        const int last = static_cast<int> (input.size()) - 1;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double x = static_cast<double> (i) / ratio;
            const int first = std::max (0, static_cast<int> (std::ceil (x - half)));
            const int end = std::min (last, static_cast<int> (std::floor (x + half)));
            double sum = 0.0;
            for (int j = first; j <= end; ++j)
            {
                const double pos = std::abs (x - j) * cutoff * steps;
                const auto at = static_cast<int> (pos);
                if (at >= zeros * steps)
                    continue;
                const auto f = static_cast<float> (pos - at);
                sum += input[static_cast<std::size_t> (j)] * (k[static_cast<std::size_t> (at)] + (k[static_cast<std::size_t> (at + 1)] - k[static_cast<std::size_t> (at)]) * f);
            }
            out[i] = static_cast<float> (sum * cutoff);
        }
        return out;
    }
}
