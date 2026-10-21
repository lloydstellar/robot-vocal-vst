#pragma once

#include "play/LineScore.h"

#include <juce_data_structures/juce_data_structures.h>

/**
 * Everything the user sets in the plugin, kept in one ValueTree so the host
 * saves it with the Live Set and the panel can listen to it. The tempo and
 * the sample rate are not in it: they come from the host.
 */
namespace songState
{
    namespace ids
    {
        inline const juce::Identifier root { "RobotVocal" };
        inline const juce::Identifier version { "version" };
        inline const juce::Identifier title { "title" };
        inline const juce::Identifier lyrics { "lyrics" };
        inline const juce::Identifier flow { "flow" };
        inline const juce::Identifier voice { "voice" };
        inline const juce::Identifier effect { "effect" };
        inline const juce::Identifier motion { "motion" };
        inline const juce::Identifier space { "space" };
        inline const juce::Identifier feel { "feel" };
        /** Negative: the flow's own gate. */
        inline const juce::Identifier gate { "gate" };
        /** Negative: the voice's own note. */
        inline const juce::Identifier note { "note" };
        inline const juce::Identifier baseKey { "baseKey" };
        /** The width of the plugin window, in pixels at 100 %. */
        inline const juce::Identifier editorWidth { "editorWidth" };
        inline const juce::Identifier memory { "Memory" };
        inline const juce::Identifier entry { "Note" };
        inline const juce::Identifier key { "key" };
        inline const juce::Identifier start { "start" };
        inline const juce::Identifier end { "end" };
    }

    /** The lyrics a new instance starts with: one block that shows what the plugin does. */
    juce::String defaultLyrics();

    juce::ValueTree createDefault();

    /** Fills in what an older or damaged state misses. */
    void repair (juce::ValueTree& state);

    /** The song and lyrics as the renderer wants them, for this tempo and sample rate. */
    rv::ScoreRequest toRequest (const juce::ValueTree& state, double bpm, double sampleRate);

    /** "C1" for MIDI note 36, the way Ableton Live names keys (C3 is middle C). */
    juce::String keyName (int midiNote);
}
