#include "voice/formant/FormantSynth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace rv::formant
{
    namespace
    {
        constexpr int coefBlock = 16;
        constexpr double f5 = 3850.0;
    }

    void Resonator::set (double freq, double bw, double rate)
    {
        const double r = std::exp (-std::numbers::pi * bw / rate);
        c = -r * r;
        b = 2.0 * r * std::cos (2.0 * std::numbers::pi * freq / rate);
        a = 1.0 - b - c;
    }

    void AntiResonator::set (double freq, double bw, double rate)
    {
        const double r = std::exp (-std::numbers::pi * bw / rate);
        const double c0 = -r * r;
        const double b0 = 2.0 * r * std::cos (2.0 * std::numbers::pi * freq / rate);
        const double a0 = 1.0 - b0 - c0;
        a = 1.0 / a0;
        b = -b0 / a0;
        c = -c0 / a0;
    }

    void Frame::mix (const Frame& a, const Frame& b, double t)
    {
        const auto l = [t] (double x, double y) { return x + (y - x) * t; };
        f0 = l (a.f0, b.f0);
        av = l (a.av, b.av);
        ah = l (a.ah, b.ah);
        af = l (a.af, b.af);
        f1 = l (a.f1, b.f1);
        f2 = l (a.f2, b.f2);
        f3 = l (a.f3, b.f3);
        f4 = l (a.f4, b.f4);
        b1 = l (a.b1, b.b1);
        b2 = l (a.b2, b.b2);
        b3 = l (a.b3, b.b3);
        b4 = l (a.b4, b.b4);
        nasal = l (a.nasal, b.nasal);
        fricF = l (a.fricF, b.fricF);
        fricB = l (a.fricB, b.fricB);
        fricF2 = l (a.fricF2, b.fricF2);
        fricMix = l (a.fricMix, b.fricMix);
        bypass = l (a.bypass, b.bypass);
    }

    FormantSynth::FormantSynth (double sampleRate, Source s, int seed)
        : rate (sampleRate), source (s), noise (static_cast<std::uint32_t> (seed))
    {
        nasalPole.set (270.0, 100.0, rate);
    }

    void FormantSynth::render (const Frame& from, const Frame& to, std::vector<float>& out, int offset, int count)
    {
        int k = 0;
        while (k < count)
        {
            const int block = std::min (coefBlock, count - k);
            current.mix (from, to, (k + block / 2.0) / count);
            setCoefficients (current);
            for (int n = 0; n < block; ++n)
                out[static_cast<std::size_t> (offset + k + n)] = static_cast<float> (sample (current));
            k += block;
        }
    }

    void FormantSynth::setCoefficients (const Frame& f)
    {
        r1.set (f.f1, f.b1, rate);
        r2.set (f.f2, f.b2, rate);
        r3.set (f.f3, f.b3, rate);
        r4.set (f.f4, f.b4, rate);
        r5.set (f5, 300.0, rate);
        nasalZero.set (270.0 + 230.0 * f.nasal, 100.0, rate);
        fric1.set (f.fricF, f.fricB, rate);
        fric2.set (f.fricF2, f.fricB * 1.5, rate);
    }

    double FormantSynth::nextNoise()
    {
        noise = noise * 1'103'515'245u + 12'345u;
        return (static_cast<double> (noise >> 8) / (1 << 24)) * 2.0 - 1.0;
    }

    double FormantSynth::voice (double f0)
    {
        phase += f0 / rate;
        if (phase >= 1.0)
            phase -= 1.0;
        switch (source)
        {
            case Source::glottal:
            {
                /* the derivative of a smooth glottal flow pulse, open for 60 % of the period (KLGLOTT88 shape) */
                constexpr double open = 0.6;
                if (phase < open)
                {
                    const double x = phase / open;
                    return (2.0 * x - 3.0 * x * x) * 1.2;
                }
                return 0.0;
            }
            case Source::saw:
                return (1.0 - 2.0 * phase) * 0.6;
            case Source::pulse:
                return phase < 0.18 ? 0.9 : -0.2;
        }
        return 0.0;
    }

    double FormantSynth::sample (const Frame& f)
    {
        const double n = nextNoise();
        /* voice and aspiration through the vocal tract */
        double x = voice (f.f0) * f.av + n * f.ah * 0.35;
        if (f.nasal > 0.0)
        {
            const double nasalised = nasalZero.process (nasalPole.process (x));
            x = x + (nasalised - x) * f.nasal;
        }
        const double cascade = r1.process (r2.process (r3.process (r4.process (r5.process (x)))));
        /* frication: noise with a first difference (as in Klatt's parallel branch) through its own bands, plus flat noise for f and th */
        const double fn = (n - lastNoise) * f.af;
        lastNoise = n;
        const double band = fric1.process (fn) * (1.0 - f.fricMix) + fric2.process (fn) * f.fricMix;
        const double fric = band * (1.0 - f.bypass) * 1.6 + n * f.af * f.bypass * 0.5;
        const double y = cascade + fric;
        /* remove any offset: a one-pole high-pass at about 30 Hz */
        dcOut = y - dcIn + 0.996 * dcOut;
        dcIn = y;
        return dcOut;
    }
}
