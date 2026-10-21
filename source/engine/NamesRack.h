#pragma once

#include <juce_core/juce_core.h>

#include <string>
#include <vector>

/**
 * A MIDI Effect Rack for Ableton Live that names the keys of the lyrics in
 * the piano roll. Live does not show the note names a VST3 plugin gives, but
 * it can show the names of a rack's chains on their key zones instead of note
 * names. The rack has one empty chain per line, on that line's key and named
 * after it; it changes nothing in the notes that pass.
 */
namespace namesRack
{
    /** The rack as Live's preset XML (an .adg file is this, gzipped). */
    juce::String toXml (const std::vector<std::string>& lines, int baseKey, const juce::String& name);

    /** Writes the rack as an .adg file in the temp folder, for dragging onto the track before the plugin. */
    juce::File writeTemporary (const std::vector<std::string>& lines, int baseKey, const juce::String& name);
}
