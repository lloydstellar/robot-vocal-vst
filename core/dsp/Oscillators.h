#pragma once

#include "dsp/Biquad.h"

#include <array>
#include <utility>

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

        /** The song's key (rv::scale): the chord takes its third and fifth from it where it can. */
        void setKey (int key);

    private:
        /** The third and the fifth of the chord over [hz], in semitones. */
        std::pair<int, int> chordOver (double hz);

        double saw (int k, double hz);
        double pulse (int k, double hz, double width);

        Carrier kind;
        double rate;
        double pulseWidth;
        std::array<double, 7> phases {};
        Noise noise;
        double sinePhase = 0.0;
        int key = 0;
        double chordHz = 0.0;
        std::pair<int, int> chord { 3, 7 };
    };
}
