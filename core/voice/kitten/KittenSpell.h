#pragma once

#include "voice/VoiceEngine.h"

namespace rv
{
    /**
     * The talking spelling toy of 1978 as Kitten makes it: Kitten's speech,
     * encoded for the TMS5100 in 10 ms frames the way the toy's words were made
     * from recordings and placed on the beat (see KittenLine.h), spoken by the
     * chip.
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
