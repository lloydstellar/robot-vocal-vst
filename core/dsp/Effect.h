#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace rv
{
    /** A range of song frames, both ends included. */
    struct FrameRange
    {
        std::int64_t first = 0;
        std::int64_t last = 0;
    };

    /** What an effect knows about the song: the rate, the tempo, the pitch at every frame, where the buffer starts. */
    struct FxContext
    {
        double rate = 48'000.0;
        double bpm = 120.0;
        /** Song frame of sample 0 of the buffer (negative when the take starts before bar 1). */
        std::int64_t origin = 0;
        int seed = 0;
        /** Song frames of the last syllable of every line, for echo throws and tape stops. */
        std::vector<FrameRange> lineEnds;
        /** Song frames of the first syllable of every line, for reverse swells. */
        std::vector<FrameRange> lineStarts;
        /** How much of the voice is noise at a song frame: 0 voiced, 1 an s or the burst of a t. */
        std::function<double (std::int64_t)> noise = [] (std::int64_t) { return 0.0; };
        std::function<double (std::int64_t)> pitch = [] (std::int64_t) { return 130.0; };
        /** How long a room rings against its preset: 2 doubles the decay of a reverb and the echoes of a delay. */
        double spaceTime = 1.0;
        /** The song's key (rv::scale), 0 for none: a chord carrier and a tuned comb stay in it. */
        int key = 0;

        double pitchAt (int sample) const { return pitch (origin + sample); }
        double noiseAt (int sample) const { return noise (origin + sample); }

        /** Samples in [beats] beats at the song's tempo. */
        int beats (double count) const { return static_cast<int> (std::floor (count * 60.0 / bpm * rate + 0.5)); }

        /** A feedback that makes a room ring [spaceTime] times as long, held at [most] at the longest so it still dies away. */
        double longer (double feedback, double most) const
        {
            return std::abs (spaceTime - 1.0) < 1e-9 ? feedback : std::min (most, std::pow (feedback, 1.0 / spaceTime));
        }

        /** Position in bars (0.0 = bar 1 beat 1) of a sample of the buffer. */
        double bars (int sample) const { return static_cast<double> (origin + sample) * bpm / (60.0 * rate * 4); }
    };

    using Channels = std::vector<std::vector<float>>;

    /** An effect renders a whole buffer at once, the same way every time. */
    class Effect
    {
    public:
        virtual ~Effect() = default;
        virtual std::vector<float> process (const std::vector<float>& x, const FxContext& ctx) const = 0;
    };

    /** An effect that turns one or two channels into two. */
    class StereoEffect
    {
    public:
        virtual ~StereoEffect() = default;
        virtual Channels process (const Channels& channels, const FxContext& ctx) const = 0;
    };

    /** A named effect: a mono chain, a stereo effect, or nothing for the dry voice. */
    struct RobotPreset
    {
        std::string id;
        std::string name;
        std::string description;
        std::shared_ptr<const Effect> effect;
        std::shared_ptr<const StereoEffect> stereo;

        /** Runs the effect on one or two channels; a stereo effect always gives two. */
        Channels apply (const Channels& channels, const FxContext& ctx) const;

        bool isStereo() const { return stereo != nullptr; }
    };

    /**
     * The robot effects, and the movement and room after them. The ported
     * effects of the app join these lists as they are ported.
     */
    namespace robotPresets
    {
        const std::vector<RobotPreset>& robots();
        const std::vector<RobotPreset>& motions();
        const std::vector<RobotPreset>& spaces();

        const RobotPreset& robot (const std::string& id);
        const RobotPreset& motion (const std::string& id);
        const RobotPreset& space (const std::string& id);
    }
}
