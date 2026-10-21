#pragma once

#include <vector>

namespace rv
{
    /** The NRL letter-to-sound rules of 1976, one "left[match]right=phonemes" string per rule. */
    const std::vector<const char*>& nrlRules();
}
