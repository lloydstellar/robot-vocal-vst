#pragma once

#include "text/Phonemes.h"

#include <vector>

namespace rv
{
    /**
     * What sets a phoneme sounding, part by part: the voice, noise, or both. A
     * robot that replaces the voice with its own sound (a vocoder's carrier, a
     * speech chip's buzz) needs this to keep its consonants: an s spoken on a
     * pitch is a buzz, an s on noise is an s.
     */
    namespace excitation
    {
        /** A stretch of a phoneme and how much of its sound is noise: 0 voice only, 1 noise only. */
        struct Part
        {
            double start = 0.0;
            double end = 0.0;
            double noise = 0.0;

            bool voiced() const { return noise < 1.0; }
        };

        /**
         * The parts of [ph] sounding from [start] to [end] (in frames at [rate]).
         * A voiced stop (b, d, g) is a voiced closure and then a burst of noise;
         * the j of "judge" a voiced closure and then its hiss. A voiced fricative
         * (v, z) is voice and noise at once.
         */
        std::vector<Part> parts (Ph ph, double start, double end, double rate);

        /**
         * What a vocoder or a talkbox should put under [ph]: its [parts], except
         * that p, t, k and ch say nothing until their burst.
         */
        std::vector<Part> carrier (Ph ph, double start, double end, double rate);

        /** Whether [ph] ends voiced: a voiced stop ends in its burst. */
        bool endsVoiced (Ph ph);
    }
}
