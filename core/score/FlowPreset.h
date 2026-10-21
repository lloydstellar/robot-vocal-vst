#pragma once

#include <string>
#include <vector>

namespace rv
{
    /**
     * A way of putting syllables in a bar. Each bar pattern has one character per
     * slot: `X` a stressed syllable fits here, `x` an onset is fine, `R` the rhyme
     * target, `r` the second choice for the rhyme, `p` a pickup into the next
     * line, `.` rather a rest or a held syllable. Presets with two patterns
     * alternate them bar by bar.
     *
     * The patterns, densities and tempos come from docs/research/03 of the
     * Android app (section 5), which bases them on the MCFlow corpus and on the
     * tracks named in [echoes].
     */
    struct FlowPreset
    {
        std::string id;
        std::string name;
        std::vector<std::string> bars;
        int syllablesMin = 4, syllablesMax = 8;
        int bpmMin = 110, bpmMax = 130;
        double swing = 0.5;
        double offsetMs = 0.0;
        double gate = 0.85;
        int maxPickup = 3;
        /** Every word starts on a beat ("Numbers", "Technologic"). */
        bool wordOnBeat = false;
        /** The cost of an onset on a `.` slot: high for the strict robot flows, so they keep their grid. */
        double restCost = 2.0;
        /** The shortest a stressed syllable should be, in ms (see FlowPlacer). Snap flows go lower. */
        double shortestMs = 120.0;
        std::string echoes;
        /** The example beat (rv::beats) the flow is heard on in the plugin's preview. */
        std::string beat = "electro1";

        int slotsPerBar() const { return static_cast<int> (bars.front().size()); }

        const std::string& pattern (int bar) const;

        static const std::vector<FlowPreset>& all();
        static const FlowPreset& byId (const std::string& id);
        static const FlowPreset& defaultPreset() { return all().front(); }
    };
}
