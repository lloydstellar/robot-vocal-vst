#include "voice/chip/Chip.h"

#include "dsp/Lpc.h"
#include "render/Excitation.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <numbers>
#include <set>

namespace rv::chip
{
    namespace
    {
        constexpr double pi = std::numbers::pi;
        constexpr double preEmphasis = 0.7;
        constexpr double highFrom = 1800.0;
        constexpr double highBandwidth = 100.0;
        constexpr double lowBandwidth = 40.0;
        constexpr int bins = 256;
        /** The loudest frame's RMS, of full scale: the loudest vowels just touch the chip's clipping, as on the toy. */
        constexpr double level = 0.24;
        /** Frames this far below the loudest are silence. */
        constexpr double quiet = 0.01;

        /** cos(pi m / bins) for m from 0 to 2 bins; the sine is the same a quarter turn later. */
        const std::vector<double>& circle()
        {
            static const auto c = [] {
                std::vector<double> out (2 * bins);
                for (int m = 0; m < 2 * bins; ++m)
                    out[static_cast<std::size_t> (m)] = std::cos (pi * m / bins);
                return out;
            }();
            return c;
        }

        /** |X|² of [x] at [bins] frequencies from 0 to just below half the rate. */
        std::vector<double> power (const std::vector<double>& x)
        {
            const auto& c = circle();
            std::vector<double> out (bins);
            for (int b = 0; b < bins; ++b)
            {
                double re = 0.0, im = 0.0;
                for (std::size_t i = 0; i < x.size(); ++i)
                {
                    const auto m = static_cast<std::size_t> ((b * static_cast<int> (i)) % (2 * bins));
                    re += x[i] * c[m];
                    im -= x[i] * c[(m + 3 * bins / 2) % (2 * bins)];
                }
                out[static_cast<std::size_t> (b)] = re * re + im * im;
            }
            return out;
        }

        /** The chirp's power spectrum, with a floor 20 dB under its peak so its dips are not divided by almost nothing. */
        std::vector<double> chirpPower (const Tables& tables)
        {
            std::vector<double> x (tables.chirp.begin(), tables.chirp.end());
            auto p = power (x);
            const double floor = *std::max_element (p.begin(), p.end()) * 0.01;
            for (auto& v : p)
                v = std::max (v, floor);
            return p;
        }

        /** The roots of the monic polynomial [a] (a[0] = 1, degree 10), by the Durand-Kerner iteration. */
        void roots (const std::vector<double>& a, std::array<double, 10>& re, std::array<double, 10>& im)
        {
            const int n = static_cast<int> (a.size()) - 1;
            for (int i = 0; i < n; ++i)
            {
                /* start on a circle inside the unit circle, at angles that are not symmetric */
                re[static_cast<std::size_t> (i)] = 0.9 * std::cos (2 * pi * i / n + 0.4);
                im[static_cast<std::size_t> (i)] = 0.9 * std::sin (2 * pi * i / n + 0.4);
            }
            for (int iteration = 0; iteration < 500; ++iteration)
            {
                double moved = 0.0;
                for (std::size_t i = 0; i < static_cast<std::size_t> (n); ++i)
                {
                    /* p(z) by Horner */
                    double pr = 1.0, pim = 0.0;
                    for (int j = 1; j <= n; ++j)
                    {
                        const double r0 = pr * re[i] - pim * im[i] + a[static_cast<std::size_t> (j)];
                        pim = pr * im[i] + pim * re[i];
                        pr = r0;
                    }
                    /* the product of (z - z_j) over the other roots */
                    double qr = 1.0, qi = 0.0;
                    for (std::size_t j = 0; j < static_cast<std::size_t> (n); ++j)
                    {
                        if (j == i)
                            continue;
                        const double dr = re[i] - re[j];
                        const double di = im[i] - im[j];
                        const double r0 = qr * dr - qi * di;
                        qi = qr * di + qi * dr;
                        qr = r0;
                    }
                    const double d = qr * qr + qi * qi;
                    if (d < 1e-300)
                        continue;
                    const double sr = (pr * qr + pim * qi) / d;
                    const double si = (pim * qr - pr * qi) / d;
                    re[i] -= sr;
                    im[i] -= si;
                    moved = std::max (moved, std::hypot (sr, si));
                }
                if (moved < 1e-12)
                    return;
            }
        }

        /**
         * The filter of [k] (reflection coefficients 1..10) with every resonance at
         * least as wide as in speech, so no narrow formant rings on between the
         * pulses as a whistle.
         */
        std::vector<double> widen (const std::vector<double>& k)
        {
            /* reflection coefficients to the prediction polynomial, and its roots: the poles */
            std::vector<double> a { 1.0 };
            for (int i = 1; i <= 10; ++i)
            {
                std::vector<double> n (static_cast<std::size_t> (i + 1), 0.0);
                for (std::size_t j = 0; j < a.size(); ++j)
                    n[j] += a[j];
                for (std::size_t j = 0; j < a.size(); ++j)
                    n[static_cast<std::size_t> (i) - j] += k[static_cast<std::size_t> (i)] * a[j];
                a = n;
            }
            std::array<double, 10> re {}, im {};
            roots (a, re, im);
            bool changed = false;
            for (std::size_t i = 0; i < 10; ++i)
            {
                const double radius = std::hypot (re[i], im[i]);
                const double hz = std::abs (std::atan2 (im[i], re[i])) * rate / (2 * pi);
                const double floor = std::exp (-pi * (hz > highFrom ? highBandwidth : lowBandwidth) / rate);
                if (radius > floor)
                {
                    re[i] *= floor / radius;
                    im[i] *= floor / radius;
                    changed = true;
                }
            }
            if (! changed)
                return k;
            /* back: the polynomial from its roots, then step down to reflection coefficients */
            std::array<double, 11> pr {}, pim {};
            pr[0] = 1.0;
            for (std::size_t i = 0; i < 10; ++i)
                for (std::size_t j = i + 1; j >= 1; --j)
                {
                    const double r0 = pr[j] - (re[i] * pr[j - 1] - im[i] * pim[j - 1]);
                    const double i0 = pim[j] - (re[i] * pim[j - 1] + im[i] * pr[j - 1]);
                    pr[j] = r0;
                    pim[j] = i0;
                }
            std::vector<double> out (11, 0.0);
            std::vector<double> c (pr.begin(), pr.end());
            for (int m = 10; m >= 1; --m)
            {
                const double km = std::clamp (c[static_cast<std::size_t> (m)], -0.999, 0.999);
                out[static_cast<std::size_t> (m)] = km;
                std::vector<double> next (static_cast<std::size_t> (m), 0.0);
                next[0] = 1.0;
                for (int j = 1; j < m; ++j)
                    next[static_cast<std::size_t> (j)] = (c[static_cast<std::size_t> (j)] - km * c[static_cast<std::size_t> (m - j)]) / (1 - km * km);
                c = next;
            }
            return out;
        }

        struct Analysis
        {
            std::vector<double> k;
            double rms = 0.0;
        };

        /**
         * LPC of a Hamming window of [n] samples around [centre]. A voiced frame is
         * analysed with the spectrum of the chirp divided out, so the chirp through
         * the frame's filter has the spectrum of the speech again; a mild lift of
         * the highs keeps the coefficients inside the chip's tables. The RMS is of
         * the speech itself, so a word keeps its loudness.
         */
        Analysis analyse (const std::vector<float>& x, int centre, int n, const std::vector<double>* chirp)
        {
            const auto sample = [&] (int at) { return at >= 0 && at < static_cast<int> (x.size()) ? static_cast<double> (x[static_cast<std::size_t> (at)]) : 0.0; };
            std::vector<double> buf (static_cast<std::size_t> (n));
            double sum = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const int at = centre - n / 2 + i;
                const double v = sample (at);
                sum += v * v;
                buf[static_cast<std::size_t> (i)] = (v - preEmphasis * sample (at - 1)) * (0.54 - 0.46 * std::cos (2 * pi * i / (n - 1)));
            }
            const double rms = std::sqrt (sum / n);
            std::vector<double> r (11, 0.0);
            if (chirp == nullptr)
            {
                for (int lag = 0; lag <= 10; ++lag)
                    for (int i = 0; i + lag < n; ++i)
                        r[static_cast<std::size_t> (lag)] += buf[static_cast<std::size_t> (i)] * buf[static_cast<std::size_t> (i + lag)];
            }
            else
            {
                /* each bin's weight first: with the division inside the loop over the lags, Apple clang -O3 made the
                   result depend on leftover memory on Apple Silicon (the test of the encoder's frames catches it) */
                auto weights = power (buf);
                for (int b = 0; b < bins; ++b)
                    weights[static_cast<std::size_t> (b)] /= (*chirp)[static_cast<std::size_t> (b)];
                const auto& c = circle();
                for (int lag = 0; lag <= 10; ++lag)
                    for (int b = 0; b < bins; ++b)
                        r[static_cast<std::size_t> (lag)] += weights[static_cast<std::size_t> (b)] * c[static_cast<std::size_t> ((b * lag) % (2 * bins))];
            }
            return { widen (lpc::fromCorrelation (r, 10).k), rms };
        }

        /** The RMS (full scale 1) of the chip's output for this frame at an energy of 1, from the lattice in floating point. */
        double unitRms (const Tables& tables, const std::array<int, 10>& k, const Span& span)
        {
            std::array<double, 10> kv {};
            for (std::size_t j = 0; j < 10; ++j)
                kv[j] = ! span.voiced && j >= 4 ? 0.0 : tables.k[j][static_cast<std::size_t> (k[j])] / 512.0;
            std::array<double, 10> x {};
            std::array<double, 11> u {};
            const int period = span.voiced ? std::clamp (static_cast<int> (std::floor (rate / span.hz + 0.5)), 16, 400) : 0;
            const int n = span.voiced ? period * 4 : 800;
            int noise = 0x1FFF;
            double sum = 0.0;
            for (int i = 0; i < n; ++i)
            {
                /* the lattice takes energy x source / 8 */
                double source;
                if (span.voiced)
                    source = tables.chirp[static_cast<std::size_t> (std::min (i % period, static_cast<int> (tables.chirp.size()) - 1))];
                else
                {
                    const int bit = ((noise >> 12) ^ (noise >> 3) ^ (noise >> 2) ^ noise) & 1;
                    noise = ((noise << 1) | bit) & 0x1FFF;
                    source = (noise & 1) == 1 ? -64.0 : 64.0;
                }
                u[10] = source / 8;
                for (int j = 9; j >= 0; --j)
                    u[static_cast<std::size_t> (j)] = u[static_cast<std::size_t> (j + 1)] - kv[static_cast<std::size_t> (j)] * x[static_cast<std::size_t> (j)];
                for (int j = 9; j >= 1; --j)
                    x[static_cast<std::size_t> (j)] = x[static_cast<std::size_t> (j - 1)] + kv[static_cast<std::size_t> (j - 1)] * u[static_cast<std::size_t> (j - 1)];
                x[0] = u[0];
                /* the first period (or 200 samples of noise) only fills the filter */
                if (i >= n / 4)
                    sum += u[0] * u[0];
            }
            return std::sqrt (sum / (n - n / 4)) / 2048;
        }

        /** The energy code whose chip output comes closest to [target] RMS (full scale 1). */
        int energyCode (const Tables& tables, const std::array<int, 10>& k, const Span& span, double target)
        {
            const double unit = unitRms (tables, k, span);
            int best = 0;
            double error = 1e300;
            for (int e = 1; e < static_cast<int> (tables.energy.size()) - 1; ++e)
            {
                const int value = tables.energy[static_cast<std::size_t> (e)];
                if (value <= 0)
                    continue;
                const double d = std::abs (std::log (value * unit / target));
                if (d < error)
                {
                    error = d;
                    best = e;
                }
            }
            return best;
        }

        int nearest (const std::vector<int>& table, double value)
        {
            int best = 0;
            for (int i = 0; i < static_cast<int> (table.size()); ++i)
                if (std::abs (table[static_cast<std::size_t> (i)] - value) < std::abs (table[static_cast<std::size_t> (best)] - value))
                    best = i;
            return best;
        }
    }

    const Tables& Tables::tms5100()
    {
        static const Tables t = [] {
            Tables out;
            out.energy = { 0, 0, 1, 1, 2, 3, 5, 7, 10, 15, 21, 30, 43, 61, 86, 0 };
            out.k = {
                std::vector<int> { -501, -497, -493, -488, -480, -471, -460, -446, -427, -405, -378, -344, -305, -259, -206, -148,
                    -86, -21, 45, 110, 171, 227, 277, 320, 357, 388, 413, 434, 451, 464, 474, 498 },
                std::vector<int> { -349, -328, -305, -280, -252, -223, -192, -158, -124, -88, -51, -14, 23, 60, 97, 133,
                    167, 199, 230, 259, 286, 310, 333, 354, 372, 389, 404, 417, 429, 439, 449, 506 },
                std::vector<int> { -397, -365, -327, -282, -229, -170, -104, -36, 35, 104, 169, 228, 281, 326, 364, 396 },
                std::vector<int> { -369, -334, -293, -245, -191, -131, -67, -1, 64, 128, 188, 243, 291, 332, 367, 397 },
                std::vector<int> { -319, -286, -250, -211, -168, -122, -74, -25, 24, 73, 121, 167, 210, 249, 285, 318 },
                std::vector<int> { -290, -252, -209, -163, -114, -62, -9, 44, 97, 147, 194, 238, 278, 313, 344, 371 },
                std::vector<int> { -291, -256, -216, -174, -128, -80, -31, 19, 69, 117, 163, 206, 246, 283, 316, 345 },
                std::vector<int> { -218, -133, -38, 59, 152, 235, 305, 361 },
                std::vector<int> { -226, -157, -82, -3, 76, 151, 220, 280 },
                std::vector<int> { -179, -122, -61, 1, 62, 123, 179, 231 },
            };
            const int chirp[] {
                0x00, 0x2a, 0xd4, 0x32, 0xb2, 0x12, 0x25, 0x14, 0x02, 0xe1, 0xc5, 0x02, 0x5f, 0x5a, 0x05, 0x0f,
                0x26, 0xfc, 0xa5, 0xa5, 0xd6, 0xdd, 0xdc, 0xfc, 0x25, 0x2b, 0x22, 0x21, 0x0f, 0xff, 0xf8, 0xee,
                0xed, 0xef, 0xf7, 0xf6, 0xfa, 0x00, 0x03, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                0x00, 0x00, 0x00, 0x00,
            };
            for (int c : chirp)
                out.chirp.push_back (static_cast<int> (static_cast<std::int8_t> (c)));
            return out;
        }();
        return t;
    }

    std::vector<Frame> encode (const std::vector<float>& speech, double scale, const std::vector<Span>& spans, const Tables& tables)
    {
        const auto chirp = chirpPower (tables);
        std::vector<Analysis> analyses;
        for (const auto& s : spans)
            analyses.push_back (analyse (speech, static_cast<int> (s.at * scale), static_cast<int> (s.width * scale), s.voiced ? &chirp : nullptr));
        double loudest = 0.0;
        for (std::size_t i = 0; i < spans.size(); ++i)
            if (! spans[i].silent)
                loudest = std::max (loudest, analyses[i].rms);
        std::vector<Frame> out;
        for (std::size_t i = 0; i < spans.size(); ++i)
        {
            const auto& s = spans[i];
            const auto& a = analyses[i];
            Frame f { s.start, s.end, 0, {}, s.voiced, s.hz };
            for (std::size_t j = 0; j < 10; ++j)
                f.k[j] = nearest (tables.k[j], a.k[j + 1] * 512);
            f.energy = s.silent || loudest <= 0 || a.rms < loudest * quiet ? 0 : energyCode (tables, f.k, s, a.rms / loudest * level);
            out.push_back (f);
        }
        return out;
    }

    namespace
    {
        /**
         * The speech chip of the TMS5100 family, sample by sample, after MAME's
         * tms5110.cpp: integer arithmetic in the chip's bit widths, a ten-stage
         * lattice, the chirp or a 13-bit noise register as the source, eight
         * interpolation steps per frame with the chip's shifts, and an output of 8
         * bits that clips the way the chip clips. A frame's values sound from its
         * start, and the clock runs at a whole multiple of the note, so a note is in
         * tune and every period is the same.
         */
        class Synth
        {
        public:
            Synth (const Tables& t, int seed) : tables (t), rng (0x1FFF ^ (seed & 0xFFF)) {}

            std::vector<float> render (const std::vector<Frame>& frames, int length, double sampleRate)
            {
                std::vector<float> out (static_cast<std::size_t> (std::max (0, length)), 0.0f);
                if (frames.empty())
                    return out;
                double t = frames.front().start;
                int gain = 0;
                for (std::size_t j = 0; j < frames.size(); ++j)
                {
                    const auto& f = frames[j];
                    const Frame* next = j + 1 < frames.size() ? &frames[j + 1] : nullptr;
                    const Frame* previous = j > 0 ? &frames[j - 1] : nullptr;
                    const bool silent = tables.energy[static_cast<std::size_t> (f.energy)] == 0;
                    const bool fresh = previous == nullptr || tables.energy[static_cast<std::size_t> (previous->energy)] == 0 || previous->voiced != f.voiced;
                    if (silent)
                        energy = 0;
                    else
                    {
                        load (f, 0);
                        if (fresh && gain < fadeSamples)
                            clear();
                        gain = fadeSamples;
                        if (fresh)
                            pitchCount = INT_MAX;
                    }
                    const bool hold = next == nullptr || next->voiced != f.voiced || tables.energy[static_cast<std::size_t> (next->energy)] == 0
                                   || (silent && tables.energy[static_cast<std::size_t> (next->energy)] > 0);
                    int step = 0;
                    if (! f.voiced)
                        clock = rate;
                    while (t < f.end)
                    {
                        const int ip = std::clamp (static_cast<int> ((t - f.start) / (f.end - f.start) * 8), 0, 7);
                        while (! hold && ! silent && step < ip)
                            load (*next, interpolation[static_cast<std::size_t> (++step)]);
                        if (f.voiced && pitchCount >= period)
                        {
                            /* a new period, on a clock that fits this note in whole samples */
                            pitchCount = 0;
                            period = std::clamp (static_cast<int> (std::floor (rate / f.hz + 0.5)), 16, 400);
                            clock = period * f.hz;
                        }
                        const int excitation = f.voiced ? tables.chirp[static_cast<std::size_t> (std::min (pitchCount, static_cast<int> (tables.chirp.size()) - 1))] : noise();
                        if (pitchCount < INT_MAX)
                            ++pitchCount;
                        int value = lattice (excitation);
                        if (silent && gain > 0)
                        {
                            --gain;
                            if (gain == 0)
                                clear();
                        }
                        if (gain < fadeSamples)
                            value = value * gain / fadeSamples;
                        const double sample = output (value) / 128.0;
                        const double samples = sampleRate / clock;
                        spread (out, t, samples, sample);
                        t += samples;
                    }
                }
                return out;
            }

        private:
            /** Empties the lattice, as after a long silence. */
            void clear()
            {
                x.fill (0);
                u.fill (0);
                previousEnergy = 0;
            }

            /** Moves the chip's values towards [target] by a shift of [shift], 0 for at once. Unvoiced frames have k5 to k10 at zero. */
            void load (const Frame& target, int shift)
            {
                energy += (tables.energy[static_cast<std::size_t> (target.energy)] - energy) >> shift;
                for (std::size_t i = 0; i < 10; ++i)
                {
                    const int value = ! target.voiced && i >= 4 ? 0 : tables.k[i][static_cast<std::size_t> (target.k[i])];
                    k[i] += (value - k[i]) >> shift;
                }
            }

            /** Adds [value] to [out] from [at] for [length] samples, in proportion to how much of each sample it covers. */
            static void spread (std::vector<float>& out, double at, double length, double value)
            {
                double from = at;
                const double to = at + length;
                while (from < to)
                {
                    const auto i = static_cast<long long> (std::floor (from));
                    const double end = std::min (to, static_cast<double> (i) + 1.0);
                    if (i >= 0 && i < static_cast<long long> (out.size()))
                        out[static_cast<std::size_t> (i)] += static_cast<float> (value * (end - from));
                    from = end;
                }
            }

            /** One pass of the lattice, as the chip computes it, for one sample of excitation. */
            int lattice (int excitation)
            {
                u[10] = multiply (previousEnergy, excitation * 64);
                for (int i = 9; i >= 0; --i)
                    u[static_cast<std::size_t> (i)] = u[static_cast<std::size_t> (i + 1)] - multiply (k[static_cast<std::size_t> (i)], x[static_cast<std::size_t> (i)]);
                for (int i = 9; i >= 1; --i)
                    x[static_cast<std::size_t> (i)] = x[static_cast<std::size_t> (i - 1)] + multiply (k[static_cast<std::size_t> (i - 1)], u[static_cast<std::size_t> (i - 1)]);
                x[0] = u[0];
                previousEnergy = energy;
                return u[0];
            }

            /** The chip's multiplier: a coefficient of 10 bits times a value of 15 bits, shifted down 9. */
            static int multiply (int a, int b) { return (wrap (a, 10) * wrap (b, 15)) >> 9; }

            /** [v] as a signed number of [bits] bits, overflowing the way the chip's adders do. */
            static int wrap (int v, int bits)
            {
                const auto shifted = static_cast<std::uint32_t> (v) << (32 - bits);
                return static_cast<int> (shifted) >> (32 - bits);
            }

            /** The lattice's 15 bits, clipped to 12, of which the top 8 reach the speaker: -128..127. */
            static int output (int sample) { return std::clamp (wrap (sample, 15), -2048, 2047) >> 4; }

            /** The noise source: a 13-bit shift register stepped 20 times a sample, half the chirp's peak either way. */
            int noise()
            {
                for (int i = 0; i < 20; ++i)
                {
                    const int bit = ((rng >> 12) ^ (rng >> 3) ^ (rng >> 2) ^ rng) & 1;
                    rng = ((rng << 1) | bit) & 0x1FFF;
                }
                return (rng & 1) == 1 ? -64 : 64;
            }

            /** The shift of each interpolation step of a frame: step 0 is the frame's own value. */
            static constexpr std::array<int, 8> interpolation { 0, 3, 3, 3, 2, 2, 1, 1 };
            /** The fade of what rings on into a rest, in chip samples: 3 ms. */
            static constexpr int fadeSamples = 24;

            const Tables& tables;
            int energy = 0, previousEnergy = 0;
            std::array<int, 10> k {}, x {};
            std::array<int, 11> u {};
            int rng;
            int pitchCount = 0, period = 0;
            double clock = rate;
        };
    }

    std::vector<float> speak (const std::vector<Frame>& frames, int length, double sampleRate, const Tables& tables, int seed)
    {
        return Synth (tables, seed).render (frames, length, sampleRate);
    }
}

namespace rv
{
    namespace
    {
        constexpr double frameMs = 25.0;
        constexpr double analysisHz = 100.0;
        constexpr double wordGapMs = 10.0;
    }

    SpellEngine::SpellEngine (std::shared_ptr<const VoiceEngine> s, std::string voice) : source (std::move (s)), sourceVoice (std::move (voice))
    {
        list.push_back ({ id() + "/speller", "SPELLER", "LPC CHIP", "A talking spelling toy of 1978: ten poles at 8 kHz, the chirp, 8 bits", 43 });
    }

    std::vector<chip::Span> SpellEngine::spans (const TimedPhones& phones, std::int64_t origin, double sampleRate, int length)
    {
        const double longest = sampleRate * frameMs / 1000.0;
        const double narrow = sampleRate * 0.020;
        const double wide = sampleRate * 0.030;
        const double gap = sampleRate * wordGapMs / 1000.0;
        std::set<int> content;
        for (const auto& p : phones)
            if (p.stressed)
                content.insert (p.word);
        std::vector<chip::Span> keys;
        const auto rest = [&] (double at, double hz) { keys.push_back ({ at, at, at, narrow, false, hz, true }); };
        double cursor = 0.0;
        std::optional<bool> voiced;
        for (std::size_t j = 0; j < phones.size(); ++j)
        {
            const auto& p = phones[j];
            const double start = std::max (static_cast<double> (p.start - origin), cursor);
            double end = static_cast<double> (p.end - origin);
            if (j + 1 < phones.size())
            {
                const auto& next = phones[j + 1];
                /* where two words would run into each other, keep them apart the way the toy said its words */
                if (next.word != p.word && content.contains (p.word) && isVoiced (next.ph) == excitation::endsVoiced (p.ph))
                {
                    const double silence = static_cast<double> (next.start - p.end);
                    if (silence < gap)
                        end -= std::min (gap - silence, (end - start) * 0.4);
                }
            }
            if (start > cursor + 1 || keys.empty())
            {
                rest (cursor, p.pitchHz);
                voiced.reset();
            }
            for (const auto& part : excitation::parts (p.ph, start, end, sampleRate))
            {
                const double a = part.start, b = part.end;
                const bool v = part.voiced();
                const int n = std::max (1, static_cast<int> (std::ceil ((b - a) / longest)));
                const double piece = (b - a) / n;
                const double width = std::clamp (piece * 1.5, narrow, wide);
                if (voiced != v)
                    keys.push_back ({ a, a, a + piece / 2, width, v, p.pitchHz, false });
                for (int i = 0; i < n; ++i)
                {
                    const double middle = a + piece * (i + 0.5);
                    keys.push_back ({ middle, middle, middle, width, v, p.pitchHz, false });
                }
                voiced = v;
            }
            cursor = end;
        }
        rest (cursor, phones.back().pitchHz);
        /* each frame lasts until the next one starts; the last rest until the end */
        std::vector<chip::Span> out;
        for (std::size_t i = 0; i < keys.size(); ++i)
        {
            auto k = keys[i];
            k.end = i + 1 < keys.size() ? keys[i + 1].start : std::max (static_cast<double> (length), k.start + 1);
            if (k.end > k.start)
                out.push_back (k);
        }
        return out;
    }

    Rendered SpellEngine::render (const TimedPhones& phones, const std::string&, double sampleRate, int seed) const
    {
        if (phones.empty())
            return {};
        /* the source speaks on one steady pitch, so the melody does not bend the filters the chip gets */
        auto steady = phones;
        for (auto& p : steady)
            p.pitchHz = analysisHz;
        const auto speech = source->render (steady, sourceVoice, sampleRate, seed);
        if (speech.samples.empty())
            return speech;
        const auto low = resampler::convert (speech.samples, static_cast<int> (sampleRate), chip::rate);
        const auto length = static_cast<int> (speech.samples.size());
        const auto frames = chip::encode (low, chip::rate / sampleRate, spans (phones, speech.origin, sampleRate, length), chip::Tables::tms5100());
        return { speech.origin, chip::speak (frames, length, sampleRate, chip::Tables::tms5100(), seed) };
    }
}
