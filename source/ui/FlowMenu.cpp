#include "FlowMenu.h"

#include "score/FlowPreset.h"

#include <algorithm>

juce::String FlowMenu::groupOf (int bpmMin, int bpmMax)
{
    const double middle = (bpmMin + bpmMax) / 2.0;
    if (middle < 100.0)
        return "UNDER 100 BPM";
    if (middle < 120.0)
        return "100-120 BPM";
    if (middle < 145.0)
        return "120-145 BPM";
    return "145+ BPM";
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
        menu.choices.emplace_back (juce::String(), "SAME AS SONG");
        menu.groups.emplace_back();
    }
    for (const auto* f : flows)
    {
        menu.choices.emplace_back (f->id, f->name);
        menu.groups.push_back (groupOf (f->bpmMin, f->bpmMax));
    }
    return menu;
}
