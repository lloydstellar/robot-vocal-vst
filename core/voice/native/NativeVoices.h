#pragma once

#include "voice/VoiceEngine.h"

#include <optional>
#include <string>
#include <vector>

namespace rv
{
    /**
     * The speech engines written in C: Flite with its kal voice and eSpeak NG.
     * Both keep global state, so every call goes through one lock for the whole
     * process: plugin instances in one host share them.
     */
    namespace native
    {
        /**
         * Where eSpeak NG finds its data (the folder that holds phondata), in UTF-8; set before
         * its first voice renders. eSpeak opens its files with the narrow C functions, which on
         * Windows only find a path in ASCII, so there a path with other letters goes in by its
         * short (8.3) name.
         */
        void setEspeakDataPath (const std::string& path);

        /**
         * Whether eSpeak NG can read its data and its voice variants in [path]: without the data
         * its voices are silent, and without the variants every one of them sounds like eSpeak's
         * plain voice.
         */
        bool espeakDataReadable (const std::string& path);

        /** Flite's sample rate, or 0 when it cannot start. */
        int fliteRate();

        /** Flite speaking [phones] ("pau r ow ..."), each for its duration (seconds) at its pitch (Hz); -1..1 at Flite's rate. */
        std::optional<std::vector<float>> fliteRender (const std::string& phones, const std::vector<float>& durations, const std::vector<float>& f0);

        /** eSpeak NG's sample rate, or 0 when it has no data. */
        int espeakRate();

        struct EspeakTake
        {
            std::vector<float> samples;
            /** One line per phoneme: its eSpeak name and its first sample. */
            std::string events;
        };

        std::optional<EspeakTake> espeakRender (const std::string& voice, const std::string& text, int speed, int pitch, int range);
    }

    /**
     * Flite's kal voice: the diphone voice that read out so much 1990s software,
     * 8 kHz LPC. Flite takes our phone list with our durations and pitch, so
     * every phone sits exactly where it is planned.
     */
    class FliteEngine : public VoiceEngine
    {
    public:
        FliteEngine();
        std::string id() const override { return "flite"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

        /** A phone or a pause as Flite gets it: its name, how long it lasts and its pitch. */
        struct Segment
        {
            std::string name;
            float seconds;
            double hz;
        };

        /**
         * The phones as Flite speaks them, one after the other from 100 ms before
         * the first. Every phone ends on its planned end: one that had to take
         * Flite's shortest length makes the next one that much shorter, so a fast
         * line never drifts behind the beat.
         */
        static std::vector<Segment> segments (const TimedPhones& phones, double sampleRate);

    private:
        std::vector<VoiceInfo> list;
    };

    /**
     * eSpeak NG and its voice variants, robosoft and klatt among them. eSpeak
     * takes no durations, so every word is rendered from our phonemes, its vowel
     * onsets are found from eSpeak's phoneme events, each syllable is moved so
     * its vowel starts on its beat, and only the middle of each vowel is made
     * longer or shorter. The consonants stay as eSpeak made them.
     */
    class EspeakEngine : public VoiceEngine
    {
    public:
        EspeakEngine();
        std::string id() const override { return "espeak"; }
        const std::vector<VoiceInfo>& voices() const override { return list; }
        Rendered render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int seed) const override;

        /** Our phonemes in eSpeak's English notation, with ' before stressed vowels. */
        static std::string espeakPhonemes (const TimedPhones& phones);

    private:
        struct Variant
        {
            std::string id, name, description;
            int note = 45;
        };

        std::vector<Variant> variants;
        std::vector<VoiceInfo> list;
    };
}
