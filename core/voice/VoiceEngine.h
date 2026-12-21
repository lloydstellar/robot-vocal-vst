#pragma once

#include "render/TimingPlanner.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rv
{
    /** A voice the user can pick: an engine and one of its settings. */
    struct VoiceInfo
    {
        std::string id;
        std::string name;
        std::string engine;
        std::string description;
        /** The MIDI note of its monotone. */
        int note = 48;
        /** Whether the clarity chain (low cut, presence, compressor, de-esser) runs on it. */
        bool clarity = true;
    };

    /** Rendered speech: [samples] start at song frame [origin]. */
    struct Rendered
    {
        std::int64_t origin = 0;
        std::vector<float> samples;
    };

    /**
     * A speech engine. It gets phonemes with exact start and end frames and must
     * put every sound where it is told, so the vowels land on the beat.
     */
    class VoiceEngine
    {
    public:
        virtual ~VoiceEngine() = default;

        virtual std::string id() const = 0;
        virtual const std::vector<VoiceInfo>& voices() const = 0;
        virtual Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const = 0;
    };

    /** All voices of all engines, and the engine that renders a voice. */
    class VoiceRegistry
    {
    public:
        explicit VoiceRegistry (std::vector<std::shared_ptr<const VoiceEngine>> engines);

        /** The engines this build has. */
        static std::shared_ptr<const VoiceRegistry> standard();

        const std::vector<VoiceInfo>& all() const { return list; }
        const VoiceEngine& engineFor (const std::string& voiceId) const;
        const VoiceInfo* info (const std::string& voiceId) const;

    private:
        std::vector<std::shared_ptr<const VoiceEngine>> engines;
        std::vector<VoiceInfo> list;
    };
}
