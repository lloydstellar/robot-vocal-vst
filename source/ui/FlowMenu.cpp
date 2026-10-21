#include "FlowMenu.h"

#include "score/FlowPreset.h"

#include <algorithm>

juce::String FlowMenu::groupOf (int bpmMin, int bpmMax)
{
    const double middle = (bpmMin + bpmMax) / 2.0;
    if (middle < 100.0)
        return "UNDER 100 BPM";
    if (middle < 125.0)
        return "100 TO 125 BPM";
    if (middle < 135.0)
        return "125 TO 135 BPM";
    return "135 BPM AND UP";
}

FlowMenu FlowMenu::make (bool withSongFlow)
{
    std::vector<const rv::FlowPreset*> flows;
    for (const auto& f : rv::FlowPreset::all())
        flows.push_back (&f);
    std::stable_sort (flows.begin(), flows.end(), [] (const rv::FlowPreset* a, const rv::FlowPreset* b) {
        return a->bpmMin + a->bpmMax < b->bpmMin + b->bpmMax;
    });

    FlowMenu menu;
    if (withSongFlow)
    {
        menu.choices.emplace_back (juce::String(), "SONG FLOW");
        menu.groups.emplace_back();
    }
    for (const auto* f : flows)
    {
        menu.choices.emplace_back (f->id, f->name);
        menu.groups.push_back (groupOf (f->bpmMin, f->bpmMax));
    }
    return menu;
}
