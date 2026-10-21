#pragma once

#include "MidiExport.h"

#include <juce_core/juce_core.h>

/**
 * The song as a clip of Ableton Live (.alc), for the arrangement or a clip
 * slot. A MIDI file cannot say where a clip loops; a Live clip can. This one
 * starts with a bar of silence in which the first line's pickup comes in, and
 * then loops the song from the first line's bar line, with that pickup again
 * in its last beat. The notes are those of midiExport's loop, a bar later.
 */
namespace liveClip
{
    struct Layout
    {
        std::vector<midiExport::ClipNote> notes;
        /** In quarter notes from the clip's start marker. */
        double loopStart = 4.0;
        double loopEnd = 4.0;
    };

    Layout arrange (const rv::LineScore& score, int baseKey);

    /** The clip as Live's XML (an .alc file is this, gzipped), from the track template in the plugin's assets. */
    juce::String toXml (const Layout& layout, const juce::String& name);

    /** What a dragged clip depends on (its notes, its loop and the first key), as text: when it changes, the clip needs dragging again. */
    juce::String signature (const rv::LineScore& score, int baseKey);

    /** Writes the clip as an .alc file in the temp folder, for dragging into Live. */
    juce::File writeTemporary (const rv::LineScore& score, int baseKey, const juce::String& name);
}
