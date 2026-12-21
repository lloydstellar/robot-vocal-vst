#pragma once

#include <juce_core/juce_core.h>

#include <utility>
#include <vector>

/**
 * The flows as the FLOW page lists them: slowest first, in four groups of tempo,
 * a folder each, as the voices have one per bank.
 */
struct FlowMenu
{
    /** Id and name of every flow. */
    std::vector<std::pair<juce::String, juce::String>> choices;
    /** The group of every choice. */
    std::vector<juce::String> groups;

    static FlowMenu make();

    /** The tempo group a flow is in, after the middle of its tempo range. */
    static juce::String groupOf (int bpmMin, int bpmMax);
};
