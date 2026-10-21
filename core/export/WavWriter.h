#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rv
{
    enum class WavFormat { pcm16, pcm24, float32 };

    /**
     * Writes WAV files, mono or stereo: PCM 16 or 24 bit, or 32-bit float. A loop
     * gets an `acid` chunk with its tempo and number of beats (REAPER and others
     * read it; the rest skip it), and every file a LIST INFO chunk with its title
     * and the name of the program.
     */
    namespace wavWriter
    {
        struct Meta
        {
            std::string title;
            std::optional<double> bpm;
            std::optional<int> beats;
            bool loop = false;
        };

        /** [channels] of equal length, interleaved into the bytes of a WAV file. */
        std::vector<std::uint8_t> bytes (const std::vector<std::vector<float>>& channels, int sampleRate, WavFormat format, const Meta& meta);

        /** Writes the file; false when it cannot be written. */
        bool write (const std::string& path, const std::vector<std::vector<float>>& channels, int sampleRate, WavFormat format, const Meta& meta);
    }
}
