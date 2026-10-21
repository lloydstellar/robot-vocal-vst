#pragma once

#include <array>
#include <string>
#include <vector>

/*
 * The example beats of the Android app, for hearing a flow on a beat: drum
 * patterns and drum sounds made in code. They are for the preview only and
 * never reach an export.
 */
namespace rv::beats
{
    enum class Drum { kick, snare, clap, hat, openHat, cowbell, rim, tom };
    constexpr int drumCount = 8;

    /** A one-bar drum pattern: per drum 16 steps, `x` a hit, `o` a soft hit, `.` nothing. */
    struct BeatPattern
    {
        std::string id;
        std::string name;
        std::array<std::string, drumCount> tracks;
        int bpmMin = 40, bpmMax = 240;

        static const std::vector<BeatPattern>& all();
        static const BeatPattern& byId (const std::string& id);
    };

    /**
     * A drum sound in the manner of an analogue drum machine of 1980: a kick
     * that is a sine falling in pitch, a snare of two tones and noise, hats from
     * six square waves at inharmonic pitches, a cowbell from two. No samples.
     */
    std::vector<float> drumSound (Drum drum, double rate);

    /**
     * Plays a pattern on a timeline of quarter notes, block by block, without
     * allocating once prepared: for the plugin's preview.
     */
    class BeatPlayer
    {
    public:
        /** Makes the drum sounds for [sampleRate]. */
        void prepare (double sampleRate);

        /** Silence at once. */
        void reset();

        /**
         * Adds [frames] samples into [out]: what sounds of the hits so far and,
         * when [play], the hits of [pattern] from beat [fromBeat] on (quarter
         * notes from a bar line). Swing moves the second and fourth 16th of a beat.
         */
        void process (const BeatPattern& pattern, bool play, double fromBeat, double samplesPerBeat, double swing, float gain,
            float* const* out, int channels, int frames);

    private:
        struct Hit
        {
            int drum = 0;
            int position = 0;
            float gain = 0.0f;
            bool active = false;
        };

        void start (int drum, int offset, float gain);

        std::array<std::vector<float>, drumCount> kit;
        std::array<Hit, 64> hits {};
    };
}
