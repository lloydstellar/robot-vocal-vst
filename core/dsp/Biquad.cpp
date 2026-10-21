#include "dsp/Biquad.h"

#include <cmath>
#include <numbers>

namespace rv
{
    Biquad Biquad::make (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        Biquad f;
        f.b0 = b0 / a0;
        f.b1 = b1 / a0;
        f.b2 = b2 / a0;
        f.a1 = a1 / a0;
        f.a2 = a2 / a0;
        return f;
    }

    Biquad Biquad::lowPass (double freq, double q, double rate)
    {
        const double w = 2 * std::numbers::pi * freq / rate;
        const double alpha = std::sin (w) / (2 * q);
        const double c = std::cos (w);
        return make ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    Biquad Biquad::highPass (double freq, double q, double rate)
    {
        const double w = 2 * std::numbers::pi * freq / rate;
        const double alpha = std::sin (w) / (2 * q);
        const double c = std::cos (w);
        return make ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + alpha, -2 * c, 1 - alpha);
    }

    Biquad Biquad::peaking (double freq, double q, double gainDb, double rate)
    {
        const double a = std::pow (10.0, gainDb / 40);
        const double w = 2 * std::numbers::pi * freq / rate;
        const double alpha = std::sin (w) / (2 * q);
        const double c = std::cos (w);
        return make (1 + alpha * a, -2 * c, 1 - alpha * a, 1 + alpha / a, -2 * c, 1 - alpha / a);
    }

    Biquad Biquad::highShelf (double freq, double gainDb, double rate)
    {
        const double a = std::pow (10.0, gainDb / 40);
        const double w = 2 * std::numbers::pi * freq / rate;
        const double c = std::cos (w);
        const double beta = std::sin (w) * std::sqrt (2 * a);
        return make (a * ((a + 1) + (a - 1) * c + beta),
            -2 * a * ((a - 1) + (a + 1) * c),
            a * ((a + 1) + (a - 1) * c - beta),
            (a + 1) - (a - 1) * c + beta,
            2 * ((a - 1) - (a + 1) * c),
            (a + 1) - (a - 1) * c - beta);
    }

    Biquad Biquad::bandPass (double freq, double q, double rate)
    {
        const double w = 2 * std::numbers::pi * freq / rate;
        const double alpha = std::sin (w) / (2 * q);
        const double c = std::cos (w);
        return make (alpha, 0.0, -alpha, 1 + alpha, -2 * c, 1 - alpha);
    }
}
