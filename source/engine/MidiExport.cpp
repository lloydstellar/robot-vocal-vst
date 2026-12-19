#include "MidiExport.h"

#include <algorithm>
#include <cmath>

namespace midiExport
{
    namespace
    {
        constexpr double beatsPerBar = 4.0;
    }

    std::vector<ClipNote> arrange (const rv::LineScore& score, int baseKey)
    {
        std::vector<ClipNote> out;
        if (score.lines.empty())
            return out;
        /*
         * Whether the pickup of [take] starts after the step the last syllable of
         * the line before starts on, as the renderer decides when a line makes
         * way for the next one: that syllable is cut short, never left out.
         */
        const auto leavesRoom = [] (const rv::LineTake& before, const rv::LineTake& take) {
            if (before.syllables.empty() || take.syllables.empty())
                return true;
            const double lastStep = (before.syllables.back().slot + 1) * beatsPerBar / before.slotsPerBar - before.bars * beatsPerBar;
            const double pickup = take.syllables.front().slot * beatsPerBar / take.slotsPerBar;
            return pickup >= lastStep - 1e-9;
        };

        double bar = 0.0;
        const rv::LineTake* before = nullptr;
        for (int i = 0; i < static_cast<int> (score.lines.size()); ++i)
        {
            const auto& line = score.lines[static_cast<std::size_t> (i)];
            const rv::LineTake* take = line.withPickup.get();
            const double lineBar = bar * beatsPerBar;
            double start = lineBar - 1.0;
            if (i == 0 || ! score.pickups)
                start = lineBar;
            else if (take->pickupSlots > 0 && ! leavesRoom (*before, *take))
            {
                start = lineBar;
                take = line.onBar.get();
            }
            bar += take->bars;
            out.push_back ({ baseKey + i, start, bar * beatsPerBar, i, lineBar });
            before = take;
        }

        /* the first line's pickup in the last beat: round again it comes in on time */
        const auto& first = *score.lines.front().withPickup;
        if (first.pickupSlots > 0 && leavesRoom (*before, first))
            out.push_back ({ baseKey, bar * beatsPerBar - 1.0, bar * beatsPerBar, 0, bar * beatsPerBar });
        return out;
    }

    double clipLength (const std::vector<ClipNote>& notes)
    {
        double end = beatsPerBar;
        for (const auto& n : notes)
            end = std::max (end, n.end);
        return std::ceil (end / beatsPerBar) * beatsPerBar;
    }
}
