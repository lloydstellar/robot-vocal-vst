#include "score/Scale.h"

#include <cmath>

namespace rv::scale
{
    namespace
    {
        int pitchClass (int note) { return ((note % 12) + 12) % 12; }

        int fromSteps (int tonic, const int (&steps)[7])
        {
            int key = 0;
            for (const int s : steps)
                key |= 1 << pitchClass (tonic + s);
            return key;
        }
    }

    bool contains (int key, int note)
    {
        return key == 0 || (key >> pitchClass (note) & 1) != 0;
    }

    int nearest (int note, int key)
    {
        if (key == 0)
            return note;
        for (int distance = 0; distance <= 6; ++distance)
        {
            if (contains (key, note - distance))
                return note - distance;
            if (contains (key, note + distance))
                return note + distance;
        }
        return note;
    }

    double nearestHz (double hz, int key)
    {
        if (key == 0 || hz <= 0.0)
            return hz;
        /* by the distance from the pitch itself, not from the note it rounds to */
        const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
        const int below = static_cast<int> (std::floor (midi));
        int best = below;
        double distance = 13.0;
        for (int note = below - 6; note <= below + 7; ++note)
            if (contains (key, note) && std::abs (note - midi) < distance - 1e-9)
            {
                best = note;
                distance = std::abs (note - midi);
            }
        return 440.0 * std::pow (2.0, (best - 69) / 12.0);
    }

    int major (int tonic) { return fromSteps (tonic, { 0, 2, 4, 5, 7, 9, 11 }); }
    int minor (int tonic) { return fromSteps (tonic, { 0, 2, 3, 5, 7, 8, 10 }); }
}
