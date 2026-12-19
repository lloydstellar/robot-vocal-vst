#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <vector>

/**
 * The song's settings as parameters of the host, so it can automate them, show
 * them in its own parameter view and randomise them. The song state stays the
 * one place a setting is kept: a parameter follows the song, and what the host
 * changes is written into the song on the message thread. Every change but
 * LEVEL makes the plugin render again, so automation works per part of a song,
 * not per beat.
 *
 * A parameter's choices keep their order from version to version: a new voice,
 * flow or effect goes at the end of its list, or saved automation would pick
 * another one.
 */
namespace hostParameters
{
    /** LEVEL, then the song's settings. */
    juce::AudioProcessorValueTreeState::ParameterLayout layout();

    /** Keeps the parameters and the song alike, in both directions. Message thread only. */
    class Link
    {
    public:
        Link (juce::AudioProcessorValueTreeState& parameters, juce::ValueTree& song);

        /** The parameter of the song's property [id] takes its new value, and the host hears of it as a change by the user. */
        void songChanged (const juce::Identifier& id);

        /** Every parameter takes the song's value without the host hearing of it: for a new song and a loaded one. */
        void takeSong();

        /** Writes into the song what the host changed since the last look. */
        void readHost();

        /** Whether readHost is writing a change of the host into the song now. */
        bool fromHost() const { return writing; }

    private:
        struct Entry
        {
            juce::RangedAudioParameter* parameter = nullptr;
            juce::Identifier id;
            /** The song's value as the parameter's value (not normalised); a value outside the range leaves the parameter. */
            std::function<float (const juce::var&)> toParameter;
            std::function<juce::var (float)> toSong;
            /** The parameter's normalised value at the last look. */
            float seen = 0.0f;
        };

        /** The normalised value of the song's setting for [entry], or -1 when the song holds no value the parameter knows. */
        float songValue (const Entry& entry) const;

        juce::ValueTree& song;
        std::vector<Entry> entries;
        bool writing = false;
    };
}
