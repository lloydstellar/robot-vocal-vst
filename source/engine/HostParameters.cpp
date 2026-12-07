#include "engine/HostParameters.h"

#include "engine/SongState.h"
#include "dsp/Effect.h"
#include "score/FlowPreset.h"
#include "voice/VoiceEngine.h"

namespace hostParameters
{
    namespace
    {
        namespace ids = songState::ids;

        /**
         * A setting of the song as a parameter: a list of choices, each a value of
         * the song, or a percentage of a value of the song in steps.
         */
        struct Definition
        {
            const char* parameterId;
            const char* name;
            juce::Identifier songId;
            /* a list: the song's value of every choice and its name */
            std::vector<juce::var> values;
            juce::StringArray names;
            juce::var songDefault;
            /* a percentage: the range and its steps */
            float lowest = 0.0f, highest = 100.0f, step = 1.0f;

            bool isList() const { return ! values.empty(); }
        };

        Definition list (const char* parameterId, const char* name, const juce::Identifier& songId, std::vector<std::pair<juce::var, juce::String>> choices, juce::var songDefault)
        {
            Definition d { parameterId, name, songId, {}, {}, std::move (songDefault) };
            for (auto& [value, choiceName] : choices)
            {
                d.values.push_back (value);
                d.names.add (choiceName);
            }
            return d;
        }

        Definition percent (const char* parameterId, const char* name, const juce::Identifier& songId, float lowest, float highest, float step, double songDefault)
        {
            Definition d { parameterId, name, songId, {}, {}, songDefault };
            d.lowest = lowest;
            d.highest = highest;
            d.step = step;
            return d;
        }

        std::vector<std::pair<juce::var, juce::String>> presets (const std::vector<rv::RobotPreset>& all)
        {
            std::vector<std::pair<juce::var, juce::String>> out;
            for (const auto& p : all)
                out.emplace_back (juce::String (p.id), juce::String (p.name));
            return out;
        }

        /** The song's settings, in the order the host lists them after LEVEL. */
        const std::vector<Definition>& definitions()
        {
            static const std::vector<Definition> all = [] {
                std::vector<std::pair<juce::var, juce::String>> voices, flows, notes { { -1, "Its Own" } }, gates { { -1.0, "From Flow" } };
                for (const auto& v : rv::VoiceRegistry::standard()->all())
                    voices.emplace_back (juce::String (v.id), juce::String (v.name));
                for (const auto& f : rv::FlowPreset::all())
                    flows.emplace_back (juce::String (f.id), juce::String (f.name));
                for (int n = 24; n <= 84; ++n)
                    notes.emplace_back (n, songState::keyName (n));
                for (int g = 50; g <= 100; g += 5)
                    gates.emplace_back (g / 100.0, juce::String (g) + " %");
                return std::vector<Definition> {
                    list ("voice", "Voice", ids::voice, voices, "formant/unit1"),
                    list ("flow", "Flow", ids::flow, flows, juce::String (rv::FlowPreset::defaultPreset().id)),
                    list ("robot", "Robot", ids::effect, presets (rv::robotPresets::robots()), "dry"),
                    list ("motion", "Motion", ids::motion, presets (rv::robotPresets::motions()), "none"),
                    list ("space", "Space", ids::space, presets (rv::robotPresets::spaces()), "none"),
                    list ("note", "Note It Raps On", ids::note, notes, -1),
                    percent ("feel", "Laid Back", ids::feel, 0.0f, 40.0f, 5.0f, 0.0),
                    list ("gate", "Syllable Length", ids::gate, gates, -1.0),
                    percent ("robotMix", "Robot Mix", ids::robotMix, 0.0f, 100.0f, 10.0f, 1.0),
                    percent ("motionDepth", "Motion Depth", ids::motionDepth, 0.0f, 100.0f, 10.0f, 1.0),
                    percent ("spaceMix", "Space Mix", ids::spaceMix, 0.0f, 200.0f, 10.0f, 1.0),
                    percent ("spaceTime", "Space Time", ids::spaceTime, 25.0f, 400.0f, 25.0f, 1.0),
                };
            }();
            return all;
        }

        /** The choice of [values] that is [value], or -1. */
        int indexOf (const std::vector<juce::var>& values, const juce::var& value)
        {
            for (std::size_t i = 0; i < values.size(); ++i)
            {
                const auto& v = values[i];
                /* a loaded song holds its numbers as text */
                const bool same = v.isString() ? value.toString() == v.toString()
                                               : ! value.isVoid() && std::abs (static_cast<double> (value) - static_cast<double> (v)) < 1e-6;
                if (same)
                    return static_cast<int> (i);
            }
            return -1;
        }

        float toParameter (const Definition& d, const juce::var& value)
        {
            if (d.isList())
                return static_cast<float> (indexOf (d.values, value));
            if (value.isVoid())
                return -1.0f;
            return static_cast<float> (static_cast<double> (value) * 100.0);
        }

        juce::var toSong (const Definition& d, float plain)
        {
            if (d.isList())
                return d.values[static_cast<std::size_t> (juce::jlimit (0, static_cast<int> (d.values.size()) - 1, juce::roundToInt (plain)))];
            return juce::roundToInt (plain) / 100.0;
        }
    }

    juce::AudioProcessorValueTreeState::ParameterLayout layout()
    {
        juce::AudioProcessorValueTreeState::ParameterLayout layout;
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { "level", 1 },
            "Level",
            juce::NormalisableRange<float> (-60.0f, 6.0f, 0.1f, 2.0f),
            0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB")));
        for (const auto& d : definitions())
        {
            const juce::ParameterID id { d.parameterId, 2 };
            if (d.isList())
                layout.add (std::make_unique<juce::AudioParameterChoice> (id, d.name, d.names, juce::jmax (0, indexOf (d.values, d.songDefault))));
            else
                layout.add (std::make_unique<juce::AudioParameterFloat> (id, d.name,
                    juce::NormalisableRange<float> (d.lowest, d.highest, d.step),
                    toParameter (d, d.songDefault),
                    juce::AudioParameterFloatAttributes()
                        .withLabel ("%")
                        .withStringFromValueFunction ([] (float value, int) { return juce::String (juce::roundToInt (value)); })));
        }
        return layout;
    }

    Link::Link (juce::AudioProcessorValueTreeState& parameters, juce::ValueTree& songState) : song (songState)
    {
        for (const auto& d : definitions())
        {
            Entry e;
            e.parameter = parameters.getParameter (d.parameterId);
            jassert (e.parameter != nullptr);
            e.id = d.songId;
            e.toParameter = [&d] (const juce::var& value) { return hostParameters::toParameter (d, value); };
            e.toSong = [&d] (float plain) { return hostParameters::toSong (d, plain); };
            e.seen = e.parameter->getValue();
            entries.push_back (std::move (e));
        }
    }

    float Link::songValue (const Entry& entry) const
    {
        const float plain = entry.toParameter (song[entry.id]);
        return plain < 0.0f ? -1.0f : entry.parameter->convertTo0to1 (plain);
    }

    void Link::songChanged (const juce::Identifier& id)
    {
        if (writing)
            return;
        for (auto& e : entries)
            if (e.id == id)
            {
                const float value = songValue (e);
                if (value < 0.0f || juce::exactlyEqual (value, e.parameter->getValue()))
                    return;
                e.seen = value;
                e.parameter->beginChangeGesture();
                e.parameter->setValueNotifyingHost (value);
                e.parameter->endChangeGesture();
                return;
            }
    }

    void Link::takeSong()
    {
        for (auto& e : entries)
        {
            const float value = songValue (e);
            if (value >= 0.0f && ! juce::exactlyEqual (value, e.parameter->getValue()))
            {
                e.parameter->setValue (value);
                e.parameter->sendValueChangedMessageToListeners (value);
            }
            e.seen = e.parameter->getValue();
        }
    }

    void Link::readHost()
    {
        for (auto& e : entries)
        {
            const float value = e.parameter->getValue();
            if (juce::exactlyEqual (value, e.seen))
                continue;
            e.seen = value;
            const auto wanted = e.toSong (e.parameter->convertFrom0to1 (value));
            if (wanted == song[e.id])
                continue;
            const juce::ScopedValueSetter<bool> fromTheHost (writing, true);
            song.setProperty (e.id, wanted, nullptr);
        }
    }
}
