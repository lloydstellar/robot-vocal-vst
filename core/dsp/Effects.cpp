#include "dsp/Effects.h"

#include "dsp/Biquad.h"
#include "score/Scale.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

namespace rv::fx
{
    namespace
    {
        constexpr double pi = std::numbers::pi;

        int roundToInt (double x) { return static_cast<int> (std::floor (x + 0.5)); }
    }

    Buffer RingMod::process (const Buffer& x, const FxContext& ctx) const
    {
        auto mid = Biquad::peaking (1100.0, 0.8, 6.0, ctx.rate);
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double v = mid.process (x[i]) * std::sin (2 * pi * hz * static_cast<double> (i) / ctx.rate);
            out[i] = static_cast<float> (std::tanh (v * drive) / std::tanh (drive));
        }
        return out;
    }

    Buffer Comb::process (const Buffer& x, const FxContext& ctx) const
    {
        /* the comb rings at 1 / delay: in a key, on its nearest note */
        const double ringMs = ctx.key == 0 ? delayMs : 1000.0 / scale::nearestHz (1000.0 / delayMs, ctx.key);
        const auto d = static_cast<std::size_t> (std::max (1, roundToInt (ringMs * ctx.rate / 1000)));
        std::vector<double> y (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
            y[i] = x[i] + (i >= d ? feedback * y[i - d] : 0.0);
        const auto slap = slapSixteenths > 0 ? static_cast<std::size_t> (roundToInt (slapSixteenths * 60.0 / ctx.bpm / 4 * ctx.rate)) : 0;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double wet = y[i] * (1 - feedback);
            const double echo = slap > 0 && i >= slap ? x[i - slap] * slapMix : 0.0;
            out[i] = static_cast<float> (x[i] * (1 - mix) + wet * mix + echo);
        }
        return out;
    }

    Buffer Crusher::process (const Buffer& x, const FxContext& ctx) const
    {
        const double hold = ctx.rate / rate;
        float peak = 0.0f;
        for (auto v : x)
            peak = std::max (peak, std::abs (v));
        if (peak <= 0.0f)
            return x;
        const double levels = std::pow (2.0, bits - 1) / peak;
        float held = 0.0f;
        double next = 0.0;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            if (static_cast<double> (i) >= next)
            {
                held = x[i];
                next += hold;
            }
            out[i] = static_cast<float> (roundToInt (held * levels) / levels);
        }
        return out;
    }

    Buffer Phaser::process (const Buffer& x, const FxContext& ctx) const
    {
        double state[6] {};
        double fb = 0.0;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double lfo = 0.5 - 0.5 * std::cos (2 * pi * ctx.bars (static_cast<int> (i)) / barsPerCycle);
            const double f = low * std::pow (high / low, lfo);
            const double t = std::tan (pi * f / ctx.rate);
            const double a = (t - 1) / (t + 1);
            double v = x[i] + fb * feedback;
            for (auto& s : state)
            {
                const double y = a * v + s;
                s = v - a * y;
                v = y;
            }
            fb = v;
            out[i] = static_cast<float> (x[i] * (1 - mix) + v * mix);
        }
        return out;
    }

    Buffer Flanger::process (const Buffer& x, const FxContext& ctx) const
    {
        std::vector<double> y (x.size());
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double lfo = 0.5 - 0.5 * std::cos (2 * pi * ctx.bars (static_cast<int> (i)) / barsPerCycle);
            const double d = (0.4 + depthMs * lfo) * ctx.rate / 1000;
            const double j = static_cast<double> (i) - d;
            const auto k = static_cast<long long> (j);
            double delayed = 0.0;
            if (k >= 1)
            {
                const auto kk = static_cast<std::size_t> (k);
                delayed = y[kk] + (y[std::min (kk + 1, i)] - y[kk]) * (j - static_cast<double> (k));
            }
            y[i] = x[i] + delayed * feedback;
            out[i] = static_cast<float> ((x[i] + delayed) * 0.6);
        }
        return out;
    }

    Buffer Gate::process (const Buffer& x, const FxContext& ctx) const
    {
        double level = 0.0;
        const double step = 1.0 / (ctx.rate * 0.003);
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const auto sixteenths = static_cast<long long> (ctx.bars (static_cast<int> (i)) * 16);
            const auto sixteenth = static_cast<std::size_t> (((sixteenths % 16) + 16) % 16);
            const bool open = pattern[sixteenth % pattern.size()] == 'x';
            level = open ? std::min (1.0, level + step) : std::max (0.0, level - step);
            out[i] = static_cast<float> (x[i] * level);
        }
        return out;
    }

    Buffer Drive::process (const Buffer& x, const FxContext&) const
    {
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
            out[i] = static_cast<float> (std::tanh (x[i] * amount) / std::tanh (amount));
        return out;
    }

    Buffer Eq::process (const Buffer& x, const FxContext& ctx) const
    {
        std::vector<Biquad> filters;
        if (highPass > 0)
            filters.push_back (Biquad::highPass (highPass, 0.7, ctx.rate));
        if (lowPass > 0)
            filters.push_back (Biquad::lowPass (lowPass, 0.7, ctx.rate));
        for (const auto& [f, q, g] : bells)
            filters.push_back (Biquad::peaking (f, q, g, ctx.rate));
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            double v = x[i];
            for (auto& f : filters)
                v = f.process (v);
            out[i] = static_cast<float> (v);
        }
        return out;
    }

    Buffer Level::process (const Buffer& x, const FxContext& ctx) const
    {
        const auto n = static_cast<std::size_t> (static_cast<int> (ctx.rate) / 50);
        const auto count = x.size() / n;
        if (count == 0)
            return x;
        std::vector<double> frames (count);
        for (std::size_t f = 0; f < count; ++f)
        {
            double sum = 0.0;
            for (std::size_t k = 0; k < n; ++k)
            {
                const double v = x[f * n + k];
                sum += v * v;
            }
            frames[f] = sum / static_cast<double> (n);
        }
        const double loudest = *std::max_element (frames.begin(), frames.end());
        if (loudest <= 0)
            return x;
        double sum = 0.0;
        int used = 0;
        for (auto e : frames)
            if (e > loudest * 1e-4)
            {
                sum += e;
                ++used;
            }
        const double rms = std::sqrt (sum / used);
        const auto g = static_cast<float> (std::pow (10.0, db / 20) / rms);
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
            out[i] = x[i] * g;
        return out;
    }

    Buffer Compressor::process (const Buffer& x, const FxContext& ctx) const
    {
        const double attack = std::exp (-1.0 / (attackMs * ctx.rate / 1000));
        const double release = std::exp (-1.0 / (releaseMs * ctx.rate / 1000));
        double env = 0.0;
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double p = static_cast<double> (x[i]) * x[i];
            env = p > env ? attack * env + (1 - attack) * p : release * env + (1 - release) * p;
            const double db = 10 * std::log10 (env + 1e-12);
            const double over = db - thresholdDb;
            const double gainDb = over > 0 ? -over * (1 - 1 / ratio) : 0.0;
            out[i] = static_cast<float> (x[i] * std::pow (10.0, gainDb / 20));
        }
        return out;
    }

    Buffer Chain::process (const Buffer& x, const FxContext& ctx) const
    {
        Buffer buffer = x;
        for (const auto& effect : effects)
            buffer = effect->process (buffer, ctx);
        return buffer;
    }

    Buffer followVoice (Buffer out, const Buffer& voice, double rate, double releaseMs)
    {
        const double attack = std::exp (-1.0 / (0.001 * rate));
        const double release = std::exp (-1.0 / (releaseMs * rate / 1000));
        const auto hold = static_cast<int> (0.004 * rate);
        double env = 0.0;
        int held = 0;
        double peak = 1e-9;
        for (auto v : voice)
            peak = std::max (peak, static_cast<double> (std::abs (v)));
        const double open = peak * 0.01;
        for (std::size_t i = 0; i < out.size(); ++i)
        {
            const double level = i < voice.size() ? std::abs (static_cast<double> (voice[i])) : 0.0;
            if (level > open)
                held = hold;
            else if (held > 0)
                --held;
            const double target = held > 0 ? 1.0 : 0.0;
            env = target > env ? attack * env + (1 - attack) * target : release * env + (1 - release) * target;
            out[i] = static_cast<float> (out[i] * env);
        }
        return out;
    }
}
