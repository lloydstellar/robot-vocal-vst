#pragma once

#include "render/TimingPlanner.h"

#include <cstdint>
#include <vector>

namespace rv
{
    /**
     * The chain that makes the words of a vocal clear, on every voice before any
     * effect (docs/research/12 of the app): the low end cut and the presence
     * range lifted, then a fast compressor, as in a vocal chain into a vocoder.
     *
     * The lift moves loudness from the low end, which a bass line covers, to the
     * range above 2 kHz, where the formants that tell one vowel and one m or l
     * from the next are heard. It lifts the voice only: the noise of a burst, an
     * h or an s keeps its own colour. The compressor brings what is soft in the
     * voice (an m, an l, a weak vowel, the end of a syllable) up towards the
     * loudest vowels of the take, and only where a phoneme sounds, so a rest stays
     * a rest. A de-esser follows: the app knows where every s is, so nothing else
     * is touched.
     */
    namespace clarity
    {
        /** Applies the chain to [x], whose sample 0 is song frame [origin]. */
        void apply (std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, double rate);
    }

    /**
     * How late the vowels of a take sound after their step. Every engine starts a
     * vowel where it is planned, but its sound takes a moment to come up: the
     * first pulse of the voice can come most of a period later, filters ring in.
     * Measured on the vowels that start out of silence or after a hiss: the time
     * until the vowel first reaches a tenth of the loudest of its first 50 ms. The
     * median of those is how much earlier the take must start for its vowels to be
     * heard on their steps. At most 20 ms; nothing with fewer than two such vowels.
     */
    namespace onsets
    {
        /** The latency of the vowels of [x] (sample 0 is song frame [origin]), in frames. */
        std::int64_t latency (const std::vector<float>& x, std::int64_t origin, const TimedPhones& phones, double rate);
    }
}
