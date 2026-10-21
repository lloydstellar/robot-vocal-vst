#pragma once

#include "voice/VoiceEngine.h"
#include "voice/formant/FormantSynth.h"

namespace rv
{
    /**
     * The character of a voice of the formant engine: its source, the size of the
     * "mouth" (formant scale), how fast it moves between sounds, and how much of a
     * chip it is. [stepMs] above zero holds every setting for that long, the way
     * allophone chips of the 1970s jumped from sound to sound; [crushRate] and
     * [crushBits] give the grain of an early sampler.
     */
    struct FormantCharacter
    {
        std::string id;
        std::string name;
        std::string description;
        formant::Source source = formant::Source::glottal;
        double formantScale = 1.0;
        double transitionMs = 35.0;
        double stepMs = 0.0;
        int crushRate = 0;
        int crushBits = 0;
        double breath = 0.03;
        /** MIDI note of the monotone voice. */
        int note = 48;
    };

    /** Our own robot voices: a Klatt formant synthesizer driven phoneme by phoneme, so every sound starts exactly where the grid says. */
    class FormantEngine : public VoiceEngine
    {
    public:
        FormantEngine();

        std::string id() const override { return "formant"; }
        const std::vector<VoiceInfo>& voices() const override { return voiceList; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

        const FormantCharacter& character (const std::string& voiceId) const;

    private:
        std::vector<FormantCharacter> characters;
        std::vector<VoiceInfo> voiceList;
    };
}
