#pragma once

#include <cmath>
#include <cstdint>

namespace rv
{
    /** Kotlin's roundToLong: halves go up, also below zero (-2.5 becomes -2). */
    inline std::int64_t roundHalfUp (double x) { return static_cast<std::int64_t> (std::floor (x + 0.5)); }

    inline int floorDiv (int a, int b)
    {
        int q = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0)))
            --q;
        return q;
    }

    inline int floorMod (int a, int b) { return a - floorDiv (a, b) * b; }

    /**
     * Musical time. Positions are ticks, 480 to a quarter note, so straight 16ths
     * (120 ticks) and triplets (160 or 80 ticks) both land on whole numbers.
     *
     * Frames are always computed from the absolute tick, never by adding up beat
     * lengths: at 127 BPM a beat is 22,677.165 frames, and adding rounded beats
     * would drift by 4.4 ms after 1,270 beats.
     */
    namespace ticks
    {
        constexpr int ppq = 480;
        constexpr int beat = ppq;
        constexpr int bar = ppq * 4;
        constexpr int sixteenth = ppq / 4;

        /** Ticks per slot for a bar of [slotsPerBar] slots: 120 for 16ths, 160 for 8th triplets. */
        int perSlot (int slotsPerBar);

        inline double seconds (double tick, double bpm) { return tick * 60.0 / (bpm * ppq); }

        /** The audio frame where [tick] falls at [bpm]. */
        inline std::int64_t frame (double tick, double bpm, double sampleRate) { return roundHalfUp (tick * 60.0 * sampleRate / (bpm * ppq)); }

        /**
         * Frames in a loop of [beats] beats, written exactly as LA2L computes it
         * (rate x 60 x beats / bpm, rounded), so Live reads the same length.
         */
        inline std::int64_t loopFrames (int beats, double bpm, double sampleRate) { return roundHalfUp (sampleRate * 60.0 * beats / bpm); }

        /**
         * Swing moves the second and fourth 16th of every beat later by
         * (swing - 0.5) x 2 sixteenths: 50 % is straight, 66.7 % a triplet shuffle.
         * Other positions keep their place.
         */
        double swung (double tick, double swing);
    }
}
