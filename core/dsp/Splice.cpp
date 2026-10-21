#include "dsp/Splice.h"

#include <algorithm>
#include <limits>

namespace rv::splice
{
    namespace
    {
        constexpr int fade = 192; // 4 ms at 48 kHz

        /** Smooths the join at [at] in [out] by fading from what [src] had there before the cut. */
        void crossfade (std::vector<float>& out, int at, const std::vector<float>& src, int srcAt, int length)
        {
            for (int i = 0; i < length; ++i)
            {
                const float w = static_cast<float> (i) / static_cast<float> (length);
                const auto k = static_cast<std::size_t> (at + i);
                const auto s = static_cast<std::size_t> (srcAt + i);
                if (k < out.size() && s < src.size())
                    out[k] = src[s] * (1 - w) + out[k] * w;
            }
        }

        /**
         * Writes [count] samples of [src] from [start] at [at] in [out]. The first
         * few milliseconds fade over from [continuation], where the sound before the
         * jump would have gone on, so the jump has no seam.
         */
        void join (std::vector<float>& out, int at, const std::vector<float>& src, int continuation, int start, int count)
        {
            const int length = std::min (fade, count);
            for (int i = 0; i < count; ++i)
            {
                const float next = src[static_cast<std::size_t> (start + i)];
                const auto c = static_cast<std::size_t> (continuation + i);
                if (i < length && c < src.size())
                {
                    const float w = static_cast<float> (i) / static_cast<float> (length);
                    out[static_cast<std::size_t> (at + i)] = src[c] * (1 - w) + next * w;
                }
                else
                    out[static_cast<std::size_t> (at + i)] = next;
            }
        }

        std::vector<float> shorten (const std::vector<float>& v, int target)
        {
            const int head = target / 2;
            const int tail = target - head;
            std::vector<float> out (static_cast<std::size_t> (target));
            std::copy (v.begin(), v.begin() + head, out.begin());
            std::copy (v.end() - tail, v.end(), out.begin() + head);
            crossfade (out, head, v, head, std::min (fade, std::min (head, tail)));
            return out;
        }

        std::vector<float> lengthen (const std::vector<float>& v, int target, double rate)
        {
            const auto size = static_cast<int> (v.size());
            const int from = static_cast<int> (size * 0.3);
            const int to = static_cast<int> (size * 0.7);
            if (to - from < fade * 2)
            {
                auto out = v;
                out.resize (static_cast<std::size_t> (target), 0.0f);
                return out;
            }
            const int p = period (v, from, to, rate);
            const int loop = std::max (p, ((to - from) / p) * p);
            const int tail = size - to;
            std::vector<float> out (static_cast<std::size_t> (target), 0.0f);
            std::copy (v.begin(), v.begin() + to, out.begin());
            int n = to;
            int end = to; // where in v the sound written so far would naturally go on
            while (n + tail < target)
            {
                const int count = std::min (loop, target - tail - n);
                join (out, n, v, end, to - loop, count);
                n += count;
                end = to - loop + count;
            }
            join (out, n, v, end, to, std::min (tail, target - n));
            return out;
        }
    }

    std::vector<float> fit (const std::vector<float>& vowel, int target, double rate)
    {
        if (target <= 0)
            return {};
        if (vowel.empty())
            return std::vector<float> (static_cast<std::size_t> (target), 0.0f);
        if (target == static_cast<int> (vowel.size()))
            return vowel;
        if (target < static_cast<int> (vowel.size()))
            return shorten (vowel, target);
        return lengthen (vowel, target, rate);
    }

    int period (const std::vector<float>& v, int from, int to, double rate)
    {
        const int minLag = static_cast<int> (rate) / 400;
        const int maxLag = std::min (static_cast<int> (rate) / 66, (to - from) / 2);
        if (maxLag <= minLag)
            return std::max (1, to - from);
        int best = minLag;
        double bestScore = -std::numeric_limits<double>::infinity();
        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            double sum = 0.0;
            double energy = 1e-9;
            for (int i = from; i < to - lag; ++i)
            {
                sum += static_cast<double> (v[static_cast<std::size_t> (i)]) * v[static_cast<std::size_t> (i + lag)];
                energy += static_cast<double> (v[static_cast<std::size_t> (i + lag)]) * v[static_cast<std::size_t> (i + lag)];
            }
            const double score = sum / energy;
            if (score > bestScore)
            {
                bestScore = score;
                best = lag;
            }
        }
        return best;
    }
}
