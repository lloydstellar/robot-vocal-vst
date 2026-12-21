#include "voice/VoiceEngine.h"

#include "voice/formant/FormantEngine.h"
#include "voice/chip/Chip.h"
#include "voice/kitten/Humanoid.h"
#include "voice/kitten/KittenSpell.h"
#include "voice/native/NativeVoices.h"
#include "voice/retro/Retro.h"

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
        static const auto registry = [] {
            const auto flite = std::make_shared<const FliteEngine>();
            return std::make_shared<const VoiceRegistry> (std::vector<std::shared_ptr<const VoiceEngine>> {
                std::make_shared<const FormantEngine>(),
                std::make_shared<const MicroEngine>(),
                std::make_shared<const RetroEngine>(),
                flite,
                std::make_shared<const SpellEngine> (flite, "flite/kal"),
                std::make_shared<const EspeakEngine>(),
                /* new engines go last: the host parameter lists the voices in this order */
                std::make_shared<const KittenSpellEngine>(),
                std::make_shared<const HumanoidEngine>(),
            });
        }();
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
