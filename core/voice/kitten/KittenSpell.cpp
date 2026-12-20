#include "voice/kitten/KittenSpell.h"

#include "voice/kitten/Kitten.h"
#include "voice/kitten/KittenLine.h"

#include <algorithm>

namespace rv
{
    KittenSpellEngine::KittenSpellEngine()
    {
        list.push_back ({ id() + "/speller", "SPELLER II", "LPC CHIP", "The talking spelling toy of 1978 with a clearer source: a neural voice says each line, the chip speaks it", 43, false });
    }

    Rendered KittenSpellEngine::render (const TimedPhones& phones, const std::string&, double sampleRate, int seed) const
    {
        const auto song = kitten::place (phones, sampleRate, kitten::toySpeaker);
        if (song.frames.empty())
            return {};
        const std::vector<chip::Frame> frames (song.frames.begin(), song.frames.end());
        double last = 0.0;
        for (const auto& f : frames)
            last = std::max (last, f.end);
        const auto length = static_cast<int> (last + 0.2 * sampleRate);
        return { song.origin, chip::speak (frames, length, sampleRate, chip::Tables::tms5100(), seed) };
    }
}
