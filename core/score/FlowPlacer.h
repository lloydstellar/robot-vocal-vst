#pragma once

#include "score/FlowPreset.h"
#include "score/Ticks.h"
#include "text/Lyrics.h"

#include <algorithm>
#include <climits>
#include <map>
#include <optional>
#include <vector>

namespace rv
{
    /** A syllable on the grid: it starts on [slot] (negative: a pickup in the bar before) and lasts [length] slots. */
    struct Placed
    {
        int syllable = 0;
        int slot = 0;
        int length = 1;

        bool operator== (const Placed&) const = default;
    };

    /** Where the syllables of one line go, over [bars] bars of [slotsPerBar] slots. */
    struct LinePlacement
    {
        int bars = 1;
        int slotsPerBar = 16;
        std::vector<Placed> placed;
        double cost = 0.0;

        int startTick (const Placed& p) const { return p.slot * ticks::perSlot (slotsPerBar); }
        int lengthTicks (const Placed& p) const { return p.length * ticks::perSlot (slotsPerBar); }

        /** Slots before the line's first bar line: 0 without a pickup. */
        int pickupSlots() const { return placed.empty() ? 0 : std::max (0, -placed.front().slot); }
    };

    /**
     * Puts the syllables of a line in slots, the way a rapper would: stressed
     * syllables on strong positions, function words and unstressed syllables in
     * between, a rest at a comma and a breath at a full stop, the rhyme on the
     * preset's target slot of the last bar. It is dynamic programming over
     * syllables and slots with the cost of docs/research/03, section 4; the
     * weights there are starting values to tune by ear.
     *
     * Syllables in [locks] (syllable index to slot) stay where the user put them
     * and the rest flows around them. When the rest does not fit, locked
     * syllables next to free ones give way one by one; a line locked whole
     * that does not fit is spread evenly.
     */
    namespace flowPlacer
    {
        LinePlacement place (const std::vector<Syllable>& syllables,
            const FlowPreset& preset,
            double bpm,
            std::optional<int> bars = std::nullopt,
            const std::map<int, int>& locks = {},
            int firstFreeSlot = INT_MIN);
    }
}
