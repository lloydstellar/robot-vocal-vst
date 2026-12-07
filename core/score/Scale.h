#pragma once

namespace rv
{
    /**
     * The song's key: twelve bits, bit 0 for C, bit 1 for C# and so on; 0 for
     * no key, where every note is in it. Melodies a voice sings by itself, its
     * own note, a chord carrier and a tuned comb move into the key. Notes set
     * by hand stay where they are.
     */
    namespace scale
    {
        /** Whether MIDI [note] is in [key]. */
        bool contains (int key, int note);

        /** [note] moved to the nearest note of [key], the lower of two as near. */
        int nearest (int note, int key);

        /** [hz] moved to the frequency of the nearest note of [key]. */
        double nearestHz (double hz, int key);

        /** The major and the natural minor scale on [tonic] (0 for C). */
        int major (int tonic);
        int minor (int tonic);
    }
}
