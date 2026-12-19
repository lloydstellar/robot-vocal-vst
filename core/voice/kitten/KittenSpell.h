#pragma once

#include "voice/VoiceEngine.h"

namespace rv
{
    /**
     * The talking spelling toy of 1978 as Kitten makes it: Kitten speaks every
     * line in one go, the speech is encoded for the TMS5100 in 10 ms frames the
     * way the toy's words were made from recordings, and the frames are moved
     * onto the beat, syllable by syllable: the onset runs up to the vowel, the
     * vowel starts on the step and holds, a final stop gets a closure and a
     * burst, and the voice rings on a moment into a rest. Tuned by ear and with
     * speech recognisers on a prototype (December 2026, round 11).
     */
    class KittenSpellEngine : public VoiceEngine
    {
    public:
        KittenSpellEngine();
        std::string id() const override { return "kitten"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

    private:
        std::vector<VoiceInfo> list;
    };
}
