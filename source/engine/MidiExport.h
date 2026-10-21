#pragma once

#include "play/LineScore.h"

#include <juce_audio_basics/juce_audio_basics.h>

/**
 * The song as a MIDI clip for the arrangement: one note per line, the lines
 * one after the other in whole bars, as the flow placed them. A note starts a
 * beat before its bar line, so a line with a pickup has room for it, and lasts
 * until the next line's bar line, so its last syllables are not stopped. When
 * the line before still sounds where the pickup would start, the note starts
 * on the bar line and the line plays without its pickup, as it does when a
 * held note goes on into it.
 *
 * The clip is a loop of whole bars. The first line's note starts on the
 * clip's first bar line, and its pickup note sits in the clip's last beat, so
 * the clip runs on without a gap: the first time round the first line starts
 * on its bar line, every time after that with its pickup.
 */
namespace midiExport
{
    struct ClipNote
    {
        int key = 36;
        /** In quarter notes from the start of the clip. */
        double start = 0.0;
        double end = 0.0;
        int line = 0;
        /** The bar line the note starts its line on, in quarter notes from the start of the clip. */
        double bar = 0.0;
    };

    std::vector<ClipNote> arrange (const rv::LineScore& score, int baseKey);

    /** The length of the clip in quarter notes: whole bars. */
    double clipLength (const std::vector<ClipNote>& notes);

    juce::MidiFile toMidiFile (const std::vector<ClipNote>& notes, double bpm, const juce::String& name);

    /** Writes the clip as a .mid file in the temp folder, for dragging into the host. */
    juce::File writeTemporary (const rv::LineScore& score, int baseKey, const juce::String& name);
}
