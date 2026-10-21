#include "SongState.h"

namespace songState
{
    juce::String defaultLyrics()
    {
        return "I am the voice of the machine\n"
               "Every word right on the beat\n"
               "Turn the dial, push the key\n"
               "Robot vocal, talk to me";
    }

    juce::ValueTree createDefault()
    {
        juce::ValueTree state (ids::root);
        repair (state);
        return state;
    }

    void repair (juce::ValueTree& state)
    {
        const auto ensure = [&state] (const juce::Identifier& id, const juce::var& value) {
            if (! state.hasProperty (id))
                state.setProperty (id, value, nullptr);
        };
        ensure (ids::version, 1);
        ensure (ids::title, "Robot Vocal");
        ensure (ids::lyrics, defaultLyrics());
        ensure (ids::flow, juce::String (rv::FlowPreset::defaultPreset().id));
        ensure (ids::voice, "formant/unit1");
        ensure (ids::effect, "dry");
        ensure (ids::motion, "none");
        ensure (ids::space, "none");
        ensure (ids::feel, 0.0);
        ensure (ids::gate, -1.0);
        ensure (ids::note, -1);
        ensure (ids::baseKey, 36);
        ensure (ids::editorWidth, 1000);
        if (! state.getChildWithName (ids::memory).isValid())
            state.appendChild (juce::ValueTree (ids::memory), nullptr);
    }

    rv::ScoreRequest toRequest (const juce::ValueTree& state, double bpm, double sampleRate)
    {
        rv::ScoreRequest request;
        auto& song = request.song;
        song.id = state[ids::title].toString().toStdString();
        song.title = song.id;
        song.bpm = bpm;
        song.flow = state[ids::flow].toString().toStdString();
        song.voice = state[ids::voice].toString().toStdString();
        song.effect = state[ids::effect].toString().toStdString();
        song.motion = state[ids::motion].toString().toStdString();
        song.space = state[ids::space].toString().toStdString();
        song.feel = static_cast<double> (state[ids::feel]);
        if (const double gate = state[ids::gate]; gate > 0.0)
            song.gate = gate;
        if (const int note = state[ids::note]; note >= 0)
            song.note = note;
        request.lyrics = state[ids::lyrics].toString().toStdString();
        request.bpm = bpm;
        request.sampleRate = sampleRate;
        return request;
    }

    juce::String keyName (int midiNote)
    {
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        return juce::String (names[((midiNote % 12) + 12) % 12]) + juce::String (midiNote / 12 - 2);
    }
}
