#pragma once

#include <cstdint>
#include <vector>

namespace rv::formant
{
    /** A two-pole resonator (Klatt 1980): passes a band around [freq] with bandwidth [bw]. */
    class Resonator
    {
    public:
        void set (double freq, double bw, double rate);

        double process (double x)
        {
            const double y = a * x + b * y1 + c * y2;
            y2 = y1;
            y1 = y;
            return y;
        }

    private:
        double a = 0.0, b = 0.0, c = 0.0, y1 = 0.0, y2 = 0.0;
    };

    /** The matching anti-resonator (a zero pair), for the nasal zero. */
    class AntiResonator
    {
    public:
        void set (double freq, double bw, double rate);

        double process (double x)
        {
            const double y = a * x + b * x1 + c * x2;
            x2 = x1;
            x1 = x;
            return y;
        }

    private:
        double a = 1.0, b = 0.0, c = 0.0, x1 = 0.0, x2 = 0.0;
    };

    /** The shape of the voice source: a glottal pulse sounds like a voice, the others like a machine. */
    enum class Source { glottal, saw, pulse };

    /**
     * One frame of synthesizer parameters, set every [FormantSynth::frame] samples
     * and interpolated in between. Amplitudes are linear, 0 to 1.
     */
    struct Frame
    {
        double f0 = 120.0;
        double av = 0.0; // voicing
        double ah = 0.0; // aspiration (noise through the vocal tract)
        double af = 0.0; // frication (noise through the parallel bank)
        double f1 = 500.0, f2 = 1500.0, f3 = 2500.0, f4 = 3300.0;
        double b1 = 60.0, b2 = 90.0, b3 = 150.0, b4 = 250.0;
        double nasal = 0.0; // 0 oral, 1 fully nasal
        double fricF = 5000.0, fricB = 1500.0, fricF2 = 7500.0, fricMix = 0.0; // second band share
        double bypass = 0.0; // share of flat noise in the frication

        void mix (const Frame& a, const Frame& b, double t);

        void scale (double v)
        {
            av *= v;
            ah *= v;
            af *= v;
        }
    };

    /**
     * A cascade-parallel formant synthesizer after Klatt (1980): a voice source
     * through five resonators in series for vowels and voiced consonants, noise
     * through a parallel band for the hiss of s, sh and f, aspiration through the
     * vocal tract for h and the breath after p, t, k. Noise comes from a seeded
     * generator, so the same song always renders to the same samples.
     */
    class FormantSynth
    {
    public:
        /** Parameter frames every 5 ms at 48 kHz. */
        static constexpr int frame = 240;

        FormantSynth (double rate, Source source, int seed);

        /** Renders [count] samples into [out] at [offset], moving the parameters from [from] to [to]. */
        void render (const Frame& from, const Frame& to, std::vector<float>& out, int offset, int count);

    private:
        void setCoefficients (const Frame& f);
        double nextNoise();
        double voice (double f0);
        double sample (const Frame& f);

        double rate;
        Source source;
        Resonator r1, r2, r3, r4, r5, nasalPole, fric1, fric2;
        AntiResonator nasalZero;
        std::uint32_t noise;
        double phase = 0.0, dcIn = 0.0, dcOut = 0.0, lastNoise = 0.0;
        Frame current;
    };
}
