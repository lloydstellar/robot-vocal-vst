#pragma once

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

/**
 * The flows as a selector lists them: slowest first, in four groups of tempo,
 * so the list opens with a submenu per group, as the voices do per bank.
 */
struct FlowMenu
{
    /** Id and name of every flow. */
    std::vector<std::pair<juce::String, juce::String>> choices;
    /** The group of every choice; empty for a choice outside the groups. */
    std::vector<juce::String> groups;

    /** [withSongFlow]: a first choice "SAME AS SONG" (id empty) for a line that follows the song's flow. */
    static FlowMenu make (bool withSongFlow);

    /** The tempo group a flow is in, after the middle of its tempo range. */
    static juce::String groupOf (int bpmMin, int bpmMax);
};
