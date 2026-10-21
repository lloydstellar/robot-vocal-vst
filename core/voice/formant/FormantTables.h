#pragma once

#include "text/Phonemes.h"

#include <array>
#include <optional>

namespace rv::formant
{
    /** How a phoneme is made, which decides how its frames are built. */
    enum class Kind { vowel, diphthong, sonorant, nasal, fricative, aspirate, stop, affricate };

    /**
     * The target of a phoneme: formants (Hz) for an adult male voice, how much
     * voicing, aspiration and frication it has, and the noise band of its hiss.
     * Vowel formants follow Peterson and Barney (1952) and Hillenbrand et al.
     * (1995); consonant targets are the loci used in formant synthesis since
     * Klatt (1980), rounded.
     */
    struct Target
    {
        Kind kind = Kind::vowel;
        double f1 = 500.0, f2 = 1500.0, f3 = 2500.0;
        double av = 1.0;
        double ah = 0.0;
        double af = 0.0;
        double fricF = 5000.0;
        double fricB = 1500.0;
        double fricF2 = 7500.0;
        double fricMix = 0.0;
        double bypass = 0.0;
        /** The end point of a diphthong. */
        std::optional<std::array<double, 3>> to;
        /** For p, t, k, ch: noise after the release before the vowel. */
        bool aspirated = false;
        double b1 = 60.0;
    };

    const Target& target (Ph ph);
}
