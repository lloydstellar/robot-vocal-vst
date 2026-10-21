#include "voice/VoiceEngine.h"

#include "voice/formant/FormantEngine.h"

namespace rv
{
    VoiceRegistry::VoiceRegistry (std::vector<std::shared_ptr<const VoiceEngine>> e) : engines (std::move (e))
    {
        for (const auto& engine : engines)
            for (const auto& v : engine->voices())
                list.push_back (v);
    }

    std::shared_ptr<const VoiceRegistry> VoiceRegistry::standard()
    {
        static const auto registry = std::make_shared<const VoiceRegistry> (std::vector<std::shared_ptr<const VoiceEngine>> {
            std::make_shared<const FormantEngine>(),
        });
        return registry;
    }

    const VoiceEngine& VoiceRegistry::engineFor (const std::string& voiceId) const
    {
        for (const auto& engine : engines)
            if (voiceId.starts_with (engine->id() + "/"))
                return *engine;
        return *engines.front();
    }

    const VoiceInfo* VoiceRegistry::info (const std::string& voiceId) const
    {
        for (const auto& v : list)
            if (v.id == voiceId)
                return &v;
        return nullptr;
    }
}
