#pragma once

#include "dsp/Biquad.h"

#include <array>

namespace rv
{
    /** The sound a vocoder or talkbox speaks through. */
    enum class Carrier { saw, square, pulse, supersaw, chord, sub, noise };

    /**
     * Band-limited oscillators (polyBLEP) for the carriers: one call per sample,
     * at the pitch the song asks for at that moment.
     */
    class CarrierOsc
    {
    public:
        CarrierOsc (Carrier kind, double rate, int seed, double pulseWidth = 0.25);

        double next (double hz);

    private:
        double saw (int k, double hz);
        double pulse (int k, double hz, double width);

        Carrier kind;
        double rate;
        double pulseWidth;
        std::array<double, 7> phases {};
        Noise noise;
        double sinePhase = 0.0;
    };
}
