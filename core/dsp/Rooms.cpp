#include "dsp/Effects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

/* Movement after the robot and the room around it: ensembles, sweeps, repeats, delays on the beat and plates. */
namespace rv::fx
{
    namespace
    {
        constexpr double pi = std::numbers::pi;

        /** A delayed copy of [x] read between samples, silent outside it. */
        double readAt (const Buffer& x, double j)
        {
            const auto a = static_cast<long long> (std::floor (j));
            if (a < 0 || a + 1 >= static_cast<long long> (x.size()))
                return 0.0;
            const auto i = static_cast<std::size_t> (a);
            return x[i] + (x[i + 1] - x[i]) * (j - static_cast<double> (a));
        }

        /** Both channels, a mono input copied to two. */
        Channels asStereo (const Channels& c) { return c.size() >= 2 ? c : Channels { c[0], c[0] }; }

        /** The middle of a stereo pair, or the mono channel itself. */
        Buffer mid (const Channels& c)
        {
            if (c.size() == 1)
                return c[0];
            Buffer out (c[0].size());
            for (std::size_t i = 0; i < out.size(); ++i)
                out[i] = (c[0][i] + c[1][i]) * 0.5f;
            return out;
        }

        /** A one-pole low-pass followed by a one-pole high-pass: the tone of worn tape. */
        class Tone
        {
        public:
            Tone (double lp, double hp) : lp (lp), hp (hp) {}

            double process (double x)
            {
                low = (1 - lp) * x + lp * low;
                high = hp * (high + low - lastIn);
                lastIn = low;
                return high;
            }

        private:
            double lp, hp, low = 0.0, lastIn = 0.0, high = 0.0;
        };
    }

    Buffer Ensemble::process (const Buffer& x, const FxContext& ctx) const
    {
        constexpr std::array<double, 3> rates { 0.61, 0.83, 1.07 };
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double t = static_cast<double> (i) / ctx.rate;
            double sum = 0.0;
            for (std::size_t k = 0; k < rates.size(); ++k)
            {
                const double delayMs = 7.0 + 2.5 * std::sin (2 * pi * (rates[k] * t + static_cast<double> (k) / 3.0)) + 0.12 * std::sin (2 * pi * 6.1 * t + static_cast<double> (k));
                sum += readAt (x, static_cast<double> (i) - delayMs * ctx.rate / 1000);
            }
            out[i] = static_cast<float> (x[i] * (1 - mix) + sum / 3 * mix * 1.4);
        }
        return out;
    }

    Buffer FilterSweep::process (const Buffer& x, const FxContext& ctx) const
    {
        double ic1 = 0.0, ic2 = 0.0, a1 = 0.0, a2 = 0.0, a3 = 0.0;
        const double k = 1 / q;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            if (i % 32 == 0)
            {
                const double lfo = 0.5 - 0.5 * std::cos (2 * pi * ctx.bars (static_cast<int> (i)) / barsPerCycle);
                const double f = low * std::pow (high / low, lfo);
                const double g = std::tan (pi * f / ctx.rate);
                a1 = 1 / (1 + g * (g + k));
                a2 = g * a1;
                a3 = g * a2;
            }
            const double v3 = x[i] - ic2;
            const double v1 = a1 * ic1 + a2 * v3;
            const double v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2 * v1 - ic1;
            ic2 = 2 * v2 - ic2;
            out[i] = static_cast<float> (v2);
        }
        return out;
    }

    Buffer BeatRepeat::process (const Buffer& x, const FxContext& ctx) const
    {
        const int sixteenth = ctx.beats (0.25);
        const auto fade = static_cast<int> (ctx.rate * 0.002);
        Buffer out = x;
        if (sixteenth <= 0)
            return out;
        const auto size = static_cast<long long> (x.size());
        for (long long i = 0; i < size; ++i)
        {
            const double pos = ctx.bars (static_cast<int> (i)) / everyBars;
            const double inGroup = (pos - std::floor (pos)) * everyBars * 16; // 16ths since the start of the group
            const int fillStart = everyBars * 16 - fillSixteenths;
            if (inGroup < fillStart)
                continue;
            const auto intoFill = static_cast<long long> ((inGroup - fillStart) * sixteenth);
            const long long start = i - intoFill;
            const long long inSlice = intoFill % sixteenth;
            const long long source = start + inSlice;
            if (start < 0 || source >= size)
                continue;
            float w = 1.0f;
            if (inSlice < fade)
                w = static_cast<float> (inSlice) / static_cast<float> (fade);
            else if (sixteenth - inSlice < fade)
                w = static_cast<float> (sixteenth - inSlice) / static_cast<float> (fade);
            out[static_cast<std::size_t> (i)] = x[static_cast<std::size_t> (source)] * w;
        }
        return out;
    }

    Buffer TapeStop::process (const Buffer& x, const FxContext& ctx) const
    {
        Buffer out = x;
        const auto silence = static_cast<long long> (ctx.rate * 0.06);
        const auto size = static_cast<long long> (x.size());
        for (const auto& range : ctx.lineEnds)
        {
            const long long from = range.first - ctx.origin;
            const long long to = range.last - ctx.origin;
            if (from < 0 || to >= size || to - from < 2)
                continue;
            const double d = static_cast<double> (to - from);
            for (long long t = 0; t < to - from; ++t)
            {
                const double pos = static_cast<double> (from + t) - static_cast<double> (t * t) / (2 * d); // speed falls from 1 to 0
                const auto a = static_cast<long long> (pos);
                const auto b = std::min (a + 1, size - 1);
                out[static_cast<std::size_t> (from + t)] = static_cast<float> (x[static_cast<std::size_t> (a)] + (x[static_cast<std::size_t> (b)] - x[static_cast<std::size_t> (a)]) * (pos - static_cast<double> (a)));
            }
            /* the tape has stopped: what rang on after the word is gone */
            for (long long i = to; i < std::min (size, to + silence); ++i)
                out[static_cast<std::size_t> (i)] = 0.0f;
        }
        return out;
    }

    Buffer rangeMask (std::size_t size, const FxContext& ctx, const std::vector<FrameRange>& ranges)
    {
        Buffer mask (size, 0.0f);
        const int edge = std::max (1, static_cast<int> (ctx.rate * 0.005));
        const auto n = static_cast<long long> (size);
        for (const auto& range : ranges)
        {
            const long long from = std::clamp<long long> (range.first - ctx.origin, 0, n);
            const long long to = std::clamp<long long> (range.last - ctx.origin, 0, n);
            for (long long i = from; i < to; ++i)
            {
                const float inFade = std::min (1.0f, static_cast<float> (i - from) / static_cast<float> (edge));
                const float outFade = std::min (1.0f, static_cast<float> (to - i) / static_cast<float> (edge));
                auto& m = mask[static_cast<std::size_t> (i)];
                m = std::max (m, std::min (inFade, outFade));
            }
        }
        return mask;
    }

    Buffer BeatDelay::process (const Buffer& x, const FxContext& ctx) const
    {
        const auto d = static_cast<std::size_t> (std::max (1, ctx.beats (s.beats)));
        const auto send = s.onlyLineEnds ? rangeMask (x.size(), ctx, ctx.lineEnds) : Buffer {};
        std::vector<double> line (x.size(), 0.0);
        const double lp = std::exp (-2 * pi * s.highCut / ctx.rate);
        const double hp = std::exp (-2 * pi * s.lowCut / ctx.rate);
        double low = 0.0, highIn = 0.0, highOut = 0.0;
        const double feedback = ctx.longer (s.feedback, 0.85);
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double echo = i >= d ? line[i - d] : 0.0;
            /* the feedback path: a one-pole low-pass and high-pass, as worn tape does */
            low = (1 - lp) * echo + lp * low;
            highOut = hp * (highOut + low - highIn);
            highIn = low;
            double back = highOut * feedback;
            if (s.saturate)
                back = std::tanh (back * 1.5) / 1.5;
            const double input = x[i] * (send.empty() ? 1.0f : send[i]);
            line[i] = input + back;
            out[i] = static_cast<float> (x[i] + echo * s.mix);
        }
        return out;
    }

    namespace
    {
        class DampedComb
        {
        public:
            DampedComb (int size, double feedback, double damp) : buffer (static_cast<std::size_t> (std::max (1, size)), 0.0), feedback (feedback), damp (damp) {}

            double process (double x)
            {
                const double y = buffer[index];
                store = y * (1 - damp) + store * damp;
                buffer[index] = x + store * feedback;
                index = (index + 1) % buffer.size();
                return y;
            }

        private:
            std::vector<double> buffer;
            double feedback, damp;
            std::size_t index = 0;
            double store = 0.0;
        };

        class AllPass
        {
        public:
            explicit AllPass (int size) : buffer (static_cast<std::size_t> (std::max (1, size)), 0.0) {}

            double process (double x)
            {
                const double b = buffer[index];
                buffer[index] = x + b * 0.5;
                index = (index + 1) % buffer.size();
                return b - x;
            }

        private:
            std::vector<double> buffer;
            std::size_t index = 0;
        };

        constexpr std::array<int, 8> combTunings { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
        constexpr std::array<int, 4> allPassTunings { 556, 441, 341, 225 };

        /** The reverb sounds while the voice does and [gateBeats] beats longer, then closes in 10 ms. */
        Buffer gated (const Buffer& wet, const Buffer& voice, double gateBeats, const FxContext& ctx)
        {
            float peak = 1e-9f;
            for (auto v : voice)
                peak = std::max (peak, std::abs (v));
            const int hold = ctx.beats (gateBeats);
            const double close = 1.0 / (ctx.rate * 0.01);
            int left = 0;
            double level = 0.0;
            Buffer out (wet.size());
            for (std::size_t i = 0; i < wet.size(); ++i)
            {
                if (std::abs (voice[i]) > peak * 0.02f)
                    left = hold;
                else if (left > 0)
                    --left;
                level = left > 0 ? 1.0 : std::max (0.0, level - close);
                out[i] = static_cast<float> (wet[i] * level);
            }
            return out;
        }
    }

    Buffer Plate::process (const Buffer& x, const FxContext& ctx) const
    {
        const double scale = ctx.rate / 44'100.0;
        std::vector<DampedComb> combs;
        for (auto t : combTunings)
            combs.emplace_back (static_cast<int> ((t + s.spread) * scale), ctx.longer (s.room * 0.28 + 0.7, 0.985), s.damping * 0.4);
        std::vector<AllPass> allPasses;
        for (auto t : allPassTunings)
            allPasses.emplace_back (static_cast<int> ((t + s.spread) * scale));
        const auto pre = static_cast<std::size_t> (s.preDelayMs * ctx.rate / 1000);
        Buffer wet (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double input = (i >= pre ? x[i - pre] : 0.0f) * 0.015;
            double sum = 0.0;
            for (auto& c : combs)
                sum += c.process (input);
            for (auto& a : allPasses)
                sum = a.process (sum);
            wet[i] = static_cast<float> (sum);
        }
        const auto tail = s.gateBeats > 0 ? gated (wet, x, s.gateBeats * ctx.spaceTime, ctx) : wet;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
            out[i] = static_cast<float> (x[i] + tail[i] * s.mix * 3);
        return out;
    }

    Buffer ReverseSwell::process (const Buffer& x, const FxContext& ctx) const
    {
        const auto n = x.size();
        const auto mask = rangeMask (n, ctx, ctx.lineStarts);
        Buffer reversed (n);
        for (std::size_t i = 0; i < n; ++i)
            reversed[i] = x[n - 1 - i] * mask[n - 1 - i];
        /* the context runs backwards in time here, which a plate does not care about */
        const auto verb = Plate ({ room, 0.3, 1.0, 0.0, 0.0, 0 }).process (reversed, ctx);
        Buffer out (n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const auto j = n - 1 - i;
            out[i] = static_cast<float> (x[i] + (verb[j] - reversed[j]) * mix);
        }
        return out;
    }

    Channels PingPong::process (const Channels& channels, const FxContext& ctx) const
    {
        const auto x = asStereo (channels);
        const auto n = x[0].size();
        const auto d = static_cast<std::size_t> (std::max (1, ctx.beats (beats)));
        std::vector<double> lineL (n, 0.0), lineR (n, 0.0);
        const double lp = std::exp (-2 * pi * highCut / ctx.rate);
        const double hp = std::exp (-2 * pi * lowCut / ctx.rate);
        Tone toneL (lp, hp), toneR (lp, hp);
        const double back = ctx.longer (feedback, 0.85);
        Buffer left (n), right (n);
        for (std::size_t i = 0; i < n; ++i)
        {
            const double echoL = i >= d ? lineL[i - d] : 0.0;
            const double echoR = i >= d ? lineR[i - d] : 0.0;
            const double mono = (x[0][i] + x[1][i]) * 0.5;
            /* the voice goes into the left line; each line feeds the other */
            lineL[i] = mono + toneR.process (echoR) * back;
            lineR[i] = toneL.process (echoL);
            left[i] = static_cast<float> (x[0][i] + echoL * mix);
            right[i] = static_cast<float> (x[1][i] + echoR * mix);
        }
        return { left, right };
    }

    Channels WideChorus::process (const Channels& channels, const FxContext& ctx) const
    {
        const auto x = mid (channels);
        const auto src = asStereo (channels);
        const auto voice = [&] (std::size_t i, double rate, double phase) {
            const double t = static_cast<double> (i) / ctx.rate;
            const double delayMs = 9.0 + 3.0 * std::sin (2 * pi * (rate * t + phase));
            return readAt (x, static_cast<double> (i) - delayMs * ctx.rate / 1000);
        };
        Buffer left (x.size()), right (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            left[i] = static_cast<float> (src[0][i] * (1 - mix * 0.5) + voice (i, 0.67, 0.0) * mix);
            right[i] = static_cast<float> (src[1][i] * (1 - mix * 0.5) + voice (i, 0.83, 0.5) * mix);
        }
        return { left, right };
    }

    Channels AutoPan::process (const Channels& channels, const FxContext& ctx) const
    {
        const auto x = mid (channels);
        Buffer left (x.size()), right (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double pan = 0.5 + 0.5 * depth * std::sin (2 * pi * ctx.bars (static_cast<int> (i)) * 4 / beatsPerCycle);
            left[i] = static_cast<float> (x[i] * std::cos (pan * pi / 2) * 1.41);
            right[i] = static_cast<float> (x[i] * std::sin (pan * pi / 2) * 1.41);
        }
        return { left, right };
    }

    Channels StereoPlate::process (const Channels& channels, const FxContext& ctx) const
    {
        const auto x = asStereo (channels);
        const auto mono = mid (channels);
        const auto left = Plate ({ room, 0.45, 1.0, 12.0, 0.0, 0 }).process (mono, ctx);
        const auto right = Plate ({ room, 0.45, 1.0, 12.0, 0.0, 23 }).process (mono, ctx);
        /* at mix 1 a Plate returns the voice plus its full reverb; keep the reverb and add it at [mix] */
        Buffer l (mono.size()), r (mono.size());
        for (std::size_t i = 0; i < mono.size(); ++i)
        {
            l[i] = static_cast<float> (x[0][i] + (left[i] - mono[i]) * mix);
            r[i] = static_cast<float> (x[1][i] + (right[i] - mono[i]) * mix);
        }
        return { l, r };
    }
}
