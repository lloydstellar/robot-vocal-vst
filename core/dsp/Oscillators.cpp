#include "dsp/Oscillators.h"

#include <cmath>
#include <numbers>

namespace rv
{
    namespace
    {
        const double semi = std::pow (2.0, 1.0 / 12.0);
        constexpr std::array<double, 7> detune { 1.0, 1.0045, 0.9955, 1.0092, 0.9908, 1.0151, 0.9849 };

        /** The polyBLEP correction that takes the aliasing out of a jump. */
        double blep (double t, double dt)
        {
            if (t < dt)
            {
                const double x = t / dt;
                return x + x - x * x - 1;
            }
            if (t > 1 - dt)
            {
                const double x = (t - 1) / dt;
                return x * x + x + x + 1;
            }
            return 0.0;
        }
    }

    CarrierOsc::CarrierOsc (Carrier k, double r, int seed, double width) : kind (k), rate (r), pulseWidth (width), noise (seed)
    {
        for (std::size_t i = 0; i < phases.size(); ++i)
            phases[i] = static_cast<double> (i) / 7.0;
    }

    double CarrierOsc::next (double hz)
    {
        switch (kind)
        {
            case Carrier::saw:
                return saw (0, hz);
            case Carrier::square:
                return pulse (0, hz, 0.5);
            case Carrier::pulse:
                return pulse (0, hz, pulseWidth);
            case Carrier::supersaw:
            {
                double sum = 0.0;
                for (int k = 0; k < 7; ++k)
                    sum += saw (k, hz * detune[static_cast<std::size_t> (k)]);
                return sum / 3.0;
            }
            case Carrier::chord:
                /* a minor triad of two saws per note, as in the Brazen Head's choir */
                return (saw (0, hz) + saw (1, hz * 1.003) + saw (2, hz * std::pow (semi, 3)) + saw (3, hz * std::pow (semi, 3) * 0.997)
                           + saw (4, hz * std::pow (semi, 7)) + saw (5, hz * std::pow (semi, 7) * 1.002))
                     / 3.0;
            case Carrier::sub:
                sinePhase = std::fmod (sinePhase + hz / 4 / rate, 1.0);
                return pulse (0, hz / 2, 0.5) * 0.5 + saw (1, hz / 2) * 0.5 + std::sin (2 * std::numbers::pi * sinePhase) * 0.9;
            case Carrier::noise:
                return noise.next();
        }
        return 0.0;
    }

    double CarrierOsc::saw (int k, double hz)
    {
        const double dt = hz / rate;
        auto& phase = phases[static_cast<std::size_t> (k)];
        phase = std::fmod (phase + dt, 1.0);
        return 2 * phase - 1 - blep (phase, dt);
    }

    double CarrierOsc::pulse (int k, double hz, double width)
    {
        const double dt = hz / rate;
        auto& phase = phases[static_cast<std::size_t> (k)];
        phase = std::fmod (phase + dt, 1.0);
        double v = phase < width ? 1.0 : -1.0;
        v += blep (phase, dt);
        v -= blep (std::fmod (phase + 1 - width, 1.0), dt);
        return v;
    }
}
