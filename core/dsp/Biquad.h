#pragma once

#include <cstdint>

namespace rv
{
    /** A second-order filter with the coefficients of Robert Bristow-Johnson's audio EQ cookbook. */
    class Biquad
    {
    public:
        Biquad() = default;

        double process (double x)
        {
            const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1;
            x1 = x;
            y2 = y1;
            y1 = y;
            return y;
        }

        void reset() { x1 = x2 = y1 = y2 = 0.0; }

        static Biquad lowPass (double freq, double q, double rate);
        static Biquad highPass (double freq, double q, double rate);
        /** A bell: [gainDb] around [freq], flat elsewhere. */
        static Biquad peaking (double freq, double q, double gainDb, double rate);
        /** A shelf: [gainDb] above [freq], flat below, with the cookbook's steepest slope that does not overshoot. */
        static Biquad highShelf (double freq, double gainDb, double rate);
        /** Band-pass with 0 dB at the centre. */
        static Biquad bandPass (double freq, double q, double rate);

    private:
        static Biquad make (double b0, double b1, double b2, double a0, double a1, double a2);

        double b0 = 1.0, b1 = 0.0, b2 = 0.0, a1 = 0.0, a2 = 0.0;
        double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
    };

    /** White noise from a seeded linear congruential generator: the same seed, the same noise. */
    class Noise
    {
    public:
        explicit Noise (int seed) : state (static_cast<std::uint32_t> (seed)) {}

        double next()
        {
            state = state * 1'103'515'245u + 12'345u;
            return (static_cast<double> (state >> 8) / (1 << 24)) * 2.0 - 1.0;
        }

    private:
        std::uint32_t state;
    };
}
