#pragma once

#include <vector>

namespace rv
{
    /**
     * Making a vowel longer or shorter without touching the consonants around it.
     * Longer: the steady middle is repeated in whole pitch periods, joined with
     * short crossfades. Shorter: the middle is cut out, start and end are joined.
     * Monotone robot voices take this without audible seams.
     */
    namespace splice
    {
        std::vector<float> fit (const std::vector<float>& vowel, int target, double rate);

        /** The pitch period in samples of the steady part, found by autocorrelation (2.5 to 15 ms). */
        int period (const std::vector<float>& v, int from, int to, double rate);
    }
}
