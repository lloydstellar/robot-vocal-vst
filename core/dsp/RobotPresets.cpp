#include "dsp/Effect.h"

namespace rv
{
    Channels RobotPreset::apply (const Channels& channels, const FxContext& ctx) const
    {
        if (stereo)
            return stereo->process (channels, ctx);
        if (effect)
        {
            Channels out;
            for (const auto& c : channels)
                out.push_back (effect->process (c, ctx));
            return out;
        }
        return channels;
    }

    namespace robotPresets
    {
        namespace
        {
            const RobotPreset& find (const std::vector<RobotPreset>& list, const std::string& id)
            {
                for (const auto& p : list)
                    if (p.id == id)
                        return p;
                return list.front();
            }
        }

        const std::vector<RobotPreset>& robots()
        {
            static const std::vector<RobotPreset> list {
                { "dry", "DRY", "The voice as the engine made it", nullptr, nullptr },
            };
            return list;
        }

        const std::vector<RobotPreset>& motions()
        {
            static const std::vector<RobotPreset> list {
                { "none", "NONE", "No movement", nullptr, nullptr },
            };
            return list;
        }

        const std::vector<RobotPreset>& spaces()
        {
            static const std::vector<RobotPreset> list {
                { "none", "NONE", "No delay, no reverb", nullptr, nullptr },
            };
            return list;
        }

        const RobotPreset& robot (const std::string& id) { return find (robots(), id); }
        const RobotPreset& motion (const std::string& id) { return find (motions(), id); }
        const RobotPreset& space (const std::string& id) { return find (spaces(), id); }
    }
}
