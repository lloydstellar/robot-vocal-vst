#include "dsp/Effects.h"

#include "dsp/Biquad.h"
#include "dsp/Lpc.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

/* The robots that speak through a carrier: the vocoder, the talkbox and the speech chip. */
namespace rv::fx
{
    namespace
    {
        constexpr double pi = std::numbers::pi;
        constexpr int noiseSeed = 0x5EED;

        double smoothing (double ms, double rate) { return std::exp (-1.0 / (ms * rate / 1000)); }

        int roundToInt (double x) { return static_cast<int> (std::floor (x + 0.5)); }
    }

    Buffer Vocoder::process (const Buffer& x, const FxContext& ctx) const
    {
        const double rate = ctx.rate;
        const auto bands = static_cast<std::size_t> (s.bands);
        std::vector<double> freqs (bands);
        for (std::size_t b = 0; b < bands; ++b)
            freqs[b] = s.low * std::pow (s.high / s.low, static_cast<double> (b) / (s.bands - 1.0));
        std::vector<std::array<Biquad, 2>> analysis, synthesis;
        std::vector<double> env (bands, 0.0), attack (bands), release (bands);
        for (std::size_t b = 0; b < bands; ++b)
        {
            analysis.push_back ({ Biquad::bandPass (freqs[b], s.q, rate), Biquad::bandPass (freqs[b], s.q, rate) });
            synthesis.push_back ({ Biquad::bandPass (freqs[b], s.q, rate), Biquad::bandPass (freqs[b], s.q, rate) });
            attack[b] = smoothing (std::max (s.attackMs, 500.0 / freqs[b]), rate);
            release[b] = smoothing (std::max (s.releaseMs, 2000.0 / freqs[b]), rate);
        }
        auto hissFilter = Biquad::highPass (5200.0, 0.7, rate);
        CarrierOsc osc (s.carrier, rate, ctx.seed);
        osc.setKey (ctx.key);
        Noise noise (ctx.seed ^ noiseSeed);
        const double glide = smoothing (3.0, rate);
        double share = 0.0;
        const double shift = std::pow (2.0, s.octave);
        /* the pairs of narrow filters lose level; this brings a full-band signal back to about its own size */
        const double makeUp = 6.0 * std::sqrt (s.q) * std::sqrt (20.0 / s.bands);
        Buffer out (x.size());
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const double m = x[i];
            const auto at = static_cast<int> (i);
            share = glide * share + (1 - glide) * ctx.noiseAt (at);
            const double c = osc.next (ctx.pitchAt (at) * shift) * (1 - share) + noise.next() * share;
            double sum = 0.0;
            for (std::size_t b = 0; b < bands; ++b)
            {
                const double level = std::abs (analysis[b][1].process (analysis[b][0].process (m)));
                const double k = level > env[b] ? attack[b] : release[b];
                env[b] = k * env[b] + (1 - k) * level;
                sum += synthesis[b][1].process (synthesis[b][0].process (c)) * env[b];
            }
            out[i] = static_cast<float> (sum * makeUp + hissFilter.process (m) * s.hiss + m * s.dry);
        }
        return s.tightMs > 0 ? followVoice (std::move (out), x, rate, s.tightMs) : out;
    }

    Buffer Talkbox::process (const Buffer& x, const FxContext& ctx) const
    {
        const double rate = ctx.rate;
        const int n = static_cast<int> (rate * 0.016) & ~1;
        const int hop = n / 2;
        const auto size = static_cast<int> (x.size());
        std::vector<double> window (static_cast<std::size_t> (n));
        for (int i = 0; i < n; ++i)
            window[static_cast<std::size_t> (i)] = 0.5 - 0.5 * std::cos (2 * pi * i / n);
        CarrierOsc osc (carrier, rate, ctx.seed);
        osc.setKey (ctx.key);
        const double shift = std::pow (2.0, octave);
        Noise noise (ctx.seed ^ noiseSeed);
        const double glide = std::exp (-1.0 / (0.003 * rate));
        double share = 0.0;
        std::vector<double> car (static_cast<std::size_t> (size + n), 0.0);
        for (int i = 0; i < size; ++i)
        {
            share = glide * share + (1 - glide) * ctx.noiseAt (i);
            car[static_cast<std::size_t> (i)] = osc.next (ctx.pitchAt (i) * shift) * (1 - share) + noise.next() * share;
        }
        std::vector<double> out (static_cast<std::size_t> (size + n), 0.0);
        std::vector<double> frame (static_cast<std::size_t> (n)), y (static_cast<std::size_t> (n));
        for (int start = 0; start < size; start += hop)
        {
            double last = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double v = start + i < size ? x[static_cast<std::size_t> (start + i)] : 0.0;
                frame[static_cast<std::size_t> (i)] = (v - 0.95 * last) * window[static_cast<std::size_t> (i)]; // pre-emphasis lifts the formants above the low end
                last = v;
            }
            const auto lpc = lpc::analyze (frame, order);
            const double gain = std::sqrt (lpc.error / n);
            for (int i = 0; i < n; ++i)
            {
                double v = car[static_cast<std::size_t> (start + i)] * gain;
                for (int j = 1; j <= order; ++j)
                    if (i - j >= 0)
                        v -= lpc.a[static_cast<std::size_t> (j)] * y[static_cast<std::size_t> (i - j)];
                y[static_cast<std::size_t> (i)] = v;
                out[static_cast<std::size_t> (start + i)] += v * window[static_cast<std::size_t> (i)];
            }
        }
        /* undo the pre-emphasis and add the hiss of the consonants */
        auto hp = Biquad::highPass (5000.0, 0.7, rate);
        Buffer result (x.size());
        double de = 0.0;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            de = out[i] + 0.95 * de;
            result[i] = static_cast<float> (de * 1.5 + hp.process (x[i]) * hiss);
        }
        return result;
    }

    namespace
    {
        constexpr int chipRate = 8'000;
        /** The RMS of energy step 12: 0.002 times 2 to the 6th. */
        constexpr double loudestEnergy = 0.128;
        constexpr int chipFrame = 200;
        constexpr int chipOrder = 10;
        constexpr std::array<int, 11> kBits { 0, 5, 5, 4, 4, 4, 4, 4, 3, 3, 3 };
        constexpr std::array<std::int8_t, 41> chirp {
            0x00, 0x2a, -0x2c, 0x32, -0x4e, 0x12, 0x25, 0x14, 0x02, -0x1f, -0x3b, 0x02, 0x5f, 0x5a, 0x05, 0x0f,
            0x26, -0x04, -0x5b, -0x5b, -0x2a, -0x23, -0x24, -0x04, 0x25, 0x2b, 0x22, 0x21, 0x0f, -0x01, -0x08, -0x12,
            -0x13, -0x11, -0x09, -0x0a, -0x06, 0x00, 0x03, 0x02, 0x01,
        };

        /** A reflection coefficient in [bits] bits, spaced evenly on the arcsine scale where the ear is evenly sensitive. */
        double quantise (double k, int bits)
        {
            const int levels = (1 << bits) - 1;
            const double u = std::asin (std::clamp (k, -0.999, 0.999)) / (pi / 2);
            const double q = roundToInt ((u + 1) / 2 * levels) / static_cast<double> (levels) * 2 - 1;
            return std::clamp (std::sin (q * pi / 2), -0.995, 0.995);
        }

        /** Energy in 16 steps on a log scale, step 0 silent. */
        double quantiseEnergy (double rms)
        {
            if (rms < 0.002)
                return 0.0;
            const int step = std::clamp (roundToInt ((std::log (rms / 0.002) / std::log (2.0)) * 2), 1, 15);
            return 0.002 * std::pow (2.0, step / 2.0) * 3;
        }

        /**
         * Sets the loudest frame to energy step 12 of 15, as a recording was
         * levelled before it was encoded: every voice uses the chip's steps alike.
         */
        void level (Buffer& low)
        {
            double loudest = 0.0;
            for (std::size_t start = 0; start < low.size(); start += chipFrame)
            {
                const auto end = std::min (low.size(), start + chipFrame);
                double e = 0.0;
                for (auto i = start; i < end; ++i)
                    e += static_cast<double> (low[i]) * low[i];
                loudest = std::max (loudest, std::sqrt (e / static_cast<double> (end - start)));
            }
            if (loudest <= 0)
                return;
            const auto g = static_cast<float> (loudestEnergy / loudest);
            for (auto& v : low)
                v *= g;
        }
    }

    Buffer LpcChip::process (const Buffer& x, const FxContext& ctx) const
    {
        const double rate = ctx.rate;
        auto low = resampler::convert (x, static_cast<int> (rate), chipRate);
        level (low);
        const auto lowSize = static_cast<int> (low.size());
        const int frames = (lowSize + chipFrame - 1) / chipFrame;
        if (frames == 0)
            return Buffer (x.size(), 0.0f);
        const int span = chipFrame + chipFrame / 4;
        std::vector<double> window (static_cast<std::size_t> (span));
        for (int i = 0; i < span; ++i)
            window[static_cast<std::size_t> (i)] = 0.54 - 0.46 * std::cos (2 * pi * i / (span - 1));
        std::vector<std::array<double, chipOrder + 1>> ks (static_cast<std::size_t> (frames));
        std::vector<double> energy (static_cast<std::size_t> (frames));
        std::vector<bool> voiced (static_cast<std::size_t> (frames));
        std::vector<double> buf (static_cast<std::size_t> (span));
        for (int f = 0; f < frames; ++f)
        {
            int zc = 0;
            double e = 0.0;
            for (int i = 0; i < span; ++i)
            {
                const int at = f * chipFrame + i - chipFrame / 8;
                const double v = at >= 0 && at < lowSize ? low[static_cast<std::size_t> (at)] : 0.0;
                const double prev = at - 1 >= 0 && at - 1 < lowSize ? low[static_cast<std::size_t> (at - 1)] : 0.0;
                buf[static_cast<std::size_t> (i)] = (v - 0.9375 * prev) * window[static_cast<std::size_t> (i)];
                e += v * v;
                if (i > 0 && (v >= 0) != (prev >= 0))
                    ++zc;
            }
            const double rms = std::sqrt (e / span);
            const auto lpc = lpc::analyze (buf, chipOrder);
            /* the phonemes say where the voice is noise, the zero crossings where an engine hisses on its own */
            const double noise = ctx.noiseAt (static_cast<int> (static_cast<double> (f * chipFrame + chipFrame / 2) * rate / chipRate));
            voiced[static_cast<std::size_t> (f)] = noise < 1.0 && zc < span * 0.25 && rms > 0.004;
            auto& k = ks[static_cast<std::size_t> (f)];
            for (int j = 1; j <= chipOrder; ++j)
                k[static_cast<std::size_t> (j)] = quantise (lpc.k[static_cast<std::size_t> (j)], kBits[static_cast<std::size_t> (j)]);
            if (! voiced[static_cast<std::size_t> (f)])
                for (int j = 5; j <= chipOrder; ++j)
                    k[static_cast<std::size_t> (j)] = 0.0;
            energy[static_cast<std::size_t> (f)] = quantiseEnergy (rms);
        }

        /* speak it again: 8 interpolation steps per frame, as the chip did */
        Buffer out (low.size(), 0.0f);
        Noise noise (ctx.seed);
        std::array<double, chipOrder + 1> b {};
        auto chirpPos = chirp.size();
        double periodLeft = 0.0;
        const double levels = static_cast<double> (1 << (bitsOut - 1));
        for (int i = 0; i < lowSize; ++i)
        {
            const auto f = static_cast<std::size_t> (i / chipFrame);
            const int step = (i % chipFrame) * 8 / chipFrame;
            const auto next = std::min (f + 1, static_cast<std::size_t> (frames - 1));
            const double t = step / 8.0;
            const double e = energy[f] + (energy[next] - energy[f]) * t;
            double excitation;
            if (voiced[f])
            {
                periodLeft -= 1.0;
                if (periodLeft <= 0)
                {
                    chirpPos = 0;
                    periodLeft += chipRate / std::clamp (ctx.pitchAt (static_cast<int> (i * rate / chipRate)), 50.0, 400.0);
                }
                excitation = (chirpPos < chirp.size() ? chirp[chirpPos++] : 0) / 128.0;
            }
            else
                excitation = noise.next() * 0.35;
            /* lattice filter */
            double u = excitation * e;
            for (int j = chipOrder; j >= 1; --j)
            {
                const auto jj = static_cast<std::size_t> (j);
                const double k = ks[f][jj] + (ks[next][jj] - ks[f][jj]) * t;
                u -= k * b[jj - 1];
                b[jj] = b[jj - 1] + k * u;
            }
            b[0] = u;
            out[static_cast<std::size_t> (i)] = static_cast<float> (roundToInt (std::clamp (u * 4, -1.0, 1.0) * levels) / levels);
        }
        /* back to the host's rate by holding every sample: the steps of an 8 kHz DAC stay audible */
        Buffer held (x.size(), 0.0f);
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const auto at = static_cast<std::size_t> (static_cast<double> (i) * chipRate / rate);
            held[i] = at < out.size() ? out[at] : 0.0f;
        }
        return followVoice (std::move (held), x, rate, 25.0);
    }
}
