#include "score/FlowPreset.h"

#include "score/Ticks.h"

#include <stdexcept>

namespace rv
{
    namespace
    {
        struct Builder
        {
            FlowPreset p;

            Builder (std::string id, std::string name, std::vector<std::string> bars, int sMin, int sMax, int bMin, int bMax)
            {
                p.id = std::move (id);
                p.name = std::move (name);
                p.bars = std::move (bars);
                p.syllablesMin = sMin;
                p.syllablesMax = sMax;
                p.bpmMin = bMin;
                p.bpmMax = bMax;
            }

            Builder& swing (double v) { p.swing = v; return *this; }
            Builder& offsetMs (double v) { p.offsetMs = v; return *this; }
            Builder& gate (double v) { p.gate = v; return *this; }
            Builder& maxPickup (int v) { p.maxPickup = v; return *this; }
            Builder& wordOnBeat() { p.wordOnBeat = true; return *this; }
            Builder& restCost (double v) { p.restCost = v; return *this; }
            Builder& shortestMs (double v) { p.shortestMs = v; return *this; }
            Builder& echoes (std::string v) { p.echoes = std::move (v); return *this; }
            Builder& beat (std::string v) { p.beat = std::move (v); return *this; }

            FlowPreset build() const
            {
                const auto slots = p.bars.front().size();
                for (const auto& b : p.bars)
                    if (b.size() != slots)
                        throw std::logic_error (p.id + ": bars of different lengths");
                if (slots != 16 && slots != 12)
                    throw std::logic_error (p.id + ": slots per bar must be 16 or 12");
                return p;
            }
        };
    }

    const std::string& FlowPreset::pattern (int bar) const
    {
        return bars[static_cast<std::size_t> (floorMod (bar, static_cast<int> (bars.size())))];
    }

    const std::vector<FlowPreset>& FlowPreset::all()
    {
        static const std::vector<FlowPreset> presets {
            Builder ("robot8", "ROBOT 8THS", { "X.x.X.x.X.x.R.x." }, 4, 8, 110, 140).gate (0.7).maxPickup (2).restCost (10.0).echoes ("The Robots, Pocket Calculator").build(),
            Builder ("wordbeat", "WORD PER BEAT", { "X.x.X.x.X.x.R.x." }, 4, 8, 115, 140).gate (0.6).maxPickup (0).wordOnBeat().restCost (10.0).echoes ("Numbers, Technologic").build(),
            Builder ("callresp", "CALL AND RESPONSE", { "X.x.X.x.X.x.R...", "....X.x.X.x.R..." }, 4, 7, 115, 140).gate (0.75).maxPickup (1).echoes ("Planet Rock").build(),
            Builder ("electro332", "ELECTRO 3+3+2", { "X.xX.xX.X.xX.xR." }, 6, 10, 105, 140).swing (0.52).gate (0.8).echoes ("Egyptian Lover, Cybotron").beat ("electro2").build(),
            Builder ("countdown", "COUNTDOWN", { "X...X...X...R.x.", "X...X...X..R..x." }, 3, 5, 128, 136).gate (0.55).maxPickup (0).restCost (12.0).echoes ("Numbers, Expo 2000, Computer World").beat ("electro2").build(),
            Builder ("mantra", "MANTRA", { "X.x.r..pX.x.R..p" }, 5, 8, 128, 142).gate (0.8).maxPickup (1).restCost (6.0).echoes ("It's More Fun to Compute, Musique Non Stop").beat ("electro2").build(),
            Builder ("backbeat", "BACKBEAT POP", { "..x.X.x...x.X.x.", "..x.X.x...x.R.x." }, 4, 6, 128, 138).swing (0.53).gate (0.7).maxPickup (0).restCost (8.0).echoes ("Planet Rock").beat ("electro2").build(),
            Builder ("dotted", "DOTTED DRIVE", { "X..X..X..X..X.R.", "X..X..X..X.X..R." }, 5, 6, 130, 142).gate (0.9).maxPickup (1).restCost (6.0).echoes ("Aux 88, Anthony Rother").beat ("electro2").build(),
            Builder ("shuffle", "SHUFFLE BOT", { "X.xX.xX.xR.p" }, 5, 8, 128, 140).gate (0.75).maxPickup (1).echoes ("Pack Jam, Egypt Egypt").beat ("electro2").build(),
            Builder ("command", "COMMAND", { "X.x.R.x.x....ppp" }, 3, 6, 130, 142).gate (0.65).maxPickup (3).restCost (8.0).shortestMs (150.0).echoes ("Jam On It, Destroy Him My Robots").beat ("electro2").build(),
            Builder ("couplet", "OLD-SCHOOL COUPLET", { "X.x.X.x.X.xrR..." }, 6, 9, 95, 115).gate (0.85).echoes ("Kurtis Blow").build(),
            Builder ("boombap", "BOOM BAP LAID BACK", { "XxXxXxXxXxXrRxXx" }, 8, 13, 84, 100).swing (0.56).offsetMs (15.0).gate (0.9).echoes ("the MCFlow norms").beat ("boombap").build(),
            Builder ("pickup", "PICKUP FLOW", { "X.xxX.x.XxxrR.pp" }, 8, 12, 85, 100).swing (0.54).offsetMs (10.0).gate (0.9).echoes ("99 Problems").beat ("boombap").build(),
            Builder ("rapid16", "16TH RAPID FIRE", { "XxxxXxxxXxxxRxxx" }, 12, 16, 80, 100).gate (0.95).echoes ("Blazing Arrow").beat ("boombap").build(),
            Builder ("triplet", "TRIPLET FLOW", { "XxxXxxXxxRxx" }, 9, 12, 120, 150).gate (0.9).echoes ("Versace, Bad and Boujee").beat ("halftime").build(),
            Builder ("halftime", "HALF-TIME TRAP", { "X.x.x.xxX.x.x.xx", "X.x.x.xxR...x.xx" }, 6, 10, 130, 160).gate (0.85).echoes ("trap, UK drill").beat ("halftime").build(),
            Builder ("stutter", "STUTTER SNAP", { "Xx..Xx..Xx..Rx.." }, 6, 8, 130, 150).gate (0.6).restCost (4.0).shortestMs (95.0).echoes ("Scotch snaps on each beat").beat ("electro2").build(),
        };
        return presets;
    }

    const FlowPreset& FlowPreset::byId (const std::string& id)
    {
        for (const auto& p : all())
            if (p.id == id)
                return p;
        return defaultPreset();
    }
}
