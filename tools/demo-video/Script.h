#pragma once

#include "Film.h"

#include <string>
#include <vector>

/** The demo film, a one-minute reel for a phone: what happens on the panel, when, and what the captions say. */
namespace script
{
    /** Puts the whole film on [film]'s timeline; returns its length in seconds. */
    double write (Film& film);

    /** A flow the film plays, at its tempo, with the lyrics it raps there. */
    struct Part
    {
        double bpm;
        std::string flow;
        juce::String lyrics;
    };

    /** The flows the film plays, for looking at their lines with "DemoVideo info". */
    std::vector<Part> parts();
}
