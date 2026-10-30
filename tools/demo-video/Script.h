#pragma once

#include "Film.h"

#include <string>
#include <utility>
#include <vector>

/** The demo film: what happens on the panel, when, and what the captions say. */
namespace script
{
    /** Puts the whole film on [film]'s timeline; returns its length in seconds. */
    double write (Film& film);

    /** The tempos and flows the film plays, for looking at their lines with "DemoVideo info". */
    std::vector<std::pair<double, std::string>> flowsAndTempos();
}
