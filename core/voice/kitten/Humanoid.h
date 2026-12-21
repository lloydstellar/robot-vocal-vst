#pragma once

#include "voice/VoiceEngine.h"

namespace rv
{
    /**
     * Five of Kitten's voices themselves, a well-made android rather than a
     * talking toy: the speech is placed on the beat as SPELLER II's is (see
     * KittenLine.h) and resynthesised from Kitten's own sound, period by
     * period (pitch-synchronous overlap-add), so a vowel can hold and every
     * syllable sings on its note while the voice keeps its own timbre.
     */
    class HumanoidEngine : public VoiceEngine
    {
    public:
        HumanoidEngine();
        std::string id() const override { return "humanoid"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

    private:
        std::vector<VoiceInfo> list;
        std::vector<int> speakers;
    };
}
