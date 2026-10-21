#pragma once

#include "play/LineScore.h"

#include <juce_audio_basics/juce_audio_basics.h>

/**
 * The song as audio for the arrangement: the MIDI clip of midiExport played
 * through a line player of its own, block by block as a host plays it, and
 * like the clip a loop from the first line's bar line. It is the second time
 * round, of three: the first line comes in with its pickup, and what rings on
 * past the end of the loop comes back at its start, so the file loops without
 * a gap and lines up with the loop of the Live clip.
 */
namespace audioExport
{
    /**
     * Renders the clip as a loop at the score's tempo and sample rate, in
     * stereo, exactly as long as the clip. [latency] is the plugin's, in
     * samples: the clip's notes reach the player that much early, as in the host.
     */
    juce::AudioBuffer<float> render (const rv::LineScore& score, int baseKey, int latency, float gain);

    /** Writes the render as a 24-bit WAV in the temp folder, for dragging into the host. */
    juce::File writeTemporary (const rv::LineScore& score, int baseKey, int latency, float gain, const juce::String& name);
}
