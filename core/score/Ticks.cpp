#include "score/Ticks.h"

#include <stdexcept>
#include <string>

namespace rv::ticks
{
    int perSlot (int slotsPerBar)
    {
        if (slotsPerBar <= 0 || bar % slotsPerBar != 0)
            throw std::invalid_argument ("A bar of 1920 ticks cannot hold " + std::to_string (slotsPerBar) + " slots");
        return bar / slotsPerBar;
    }

    double swung (double tick, double swing)
    {
        if (swing == 0.5)
            return tick;
        const double inBeat = std::fmod (std::fmod (tick, beat) + beat, beat);
        const bool offbeat = inBeat == sixteenth || inBeat == 3.0 * sixteenth;
        return offbeat ? tick + (swing - 0.5) * 2 * sixteenth : tick;
    }
}
