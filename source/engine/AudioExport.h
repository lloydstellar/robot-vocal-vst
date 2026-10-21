#pragma once

#include "play/LineScore.h"

#include <juce_audio_basics/juce_audio_basics.h>

/**
 * The song as audio for the arrangement: the MIDI clip of midiExport played
 * through a line player of its own, block by block as a host plays it. The
 * file sounds as the plugin does on that clip and starts where the clip
 * starts, so the two line up when dropped on the same bar.
 */
namespace audioExport
{
    /**
     * Renders the clip at the score's tempo and sample rate, in stereo, with
     * what rings on after the last line. [latency] is the plugin's, in samples:
     * the clip's notes reach the player that much early, as in the host.
     */
    juce::AudioBuffer<float> render (const rv::LineScore& score, int baseKey, int latency, float gain);

    /** Writes the render as a 24-bit WAV in the temp folder, for dragging into the host. */
    juce::File writeTemporary (const rv::LineScore& score, int baseKey, int latency, float gain, const juce::String& name);
}
