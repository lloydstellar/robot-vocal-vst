#include "export/WavWriter.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>

namespace rv::wavWriter
{
    namespace
    {
        class Bytes
        {
        public:
            std::vector<std::uint8_t> data;

            Bytes& tag (const char* id)
            {
                data.insert (data.end(), id, id + 4);
                return *this;
            }

            Bytes& u16 (std::uint16_t v)
            {
                data.push_back (static_cast<std::uint8_t> (v & 0xFF));
                data.push_back (static_cast<std::uint8_t> (v >> 8));
                return *this;
            }

            Bytes& u32 (std::uint32_t v)
            {
                for (int i = 0; i < 4; ++i)
                    data.push_back (static_cast<std::uint8_t> ((v >> (8 * i)) & 0xFF));
                return *this;
            }

            Bytes& f32 (float v)
            {
                std::uint32_t bits;
                std::memcpy (&bits, &v, 4);
                return u32 (bits);
            }

            Bytes& append (const std::vector<std::uint8_t>& other)
            {
                data.insert (data.end(), other.begin(), other.end());
                return *this;
            }
        };

        /** acid: flags, root note, two unknown fields, beats, meter 4/4, tempo. */
        std::vector<std::uint8_t> acidChunk (double bpm, int beats, bool loop)
        {
            Bytes b;
            b.tag ("acid").u32 (24);
            b.u32 (loop ? 0x00 : 0x01); // bit 0: one-shot
            b.u16 (60).u16 (0x8000).f32 (0.0f);
            b.u32 (static_cast<std::uint32_t> (beats)).u16 (4).u16 (4).f32 (static_cast<float> (bpm));
            return b.data;
        }

        std::vector<std::uint8_t> infoChunk (const std::string& title)
        {
            Bytes body;
            for (const auto& [id, text] : { std::pair<const char*, std::string> { "INAM", title.substr (0, 120) }, { "ISFT", "Robot Vocal" } })
            {
                std::vector<std::uint8_t> value (text.begin(), text.end());
                value.push_back (0);
                body.tag (id).u32 (static_cast<std::uint32_t> (value.size())).append (value);
                if (value.size() % 2 == 1)
                    body.data.push_back (0);
            }
            Bytes b;
            b.tag ("LIST").u32 (static_cast<std::uint32_t> (4 + body.data.size())).tag ("INFO").append (body.data);
            return b.data;
        }

        int roundToInt (float x) { return static_cast<int> (std::floor (x + 0.5f)); }
    }

    std::vector<std::uint8_t> bytes (const std::vector<std::vector<float>>& channels, int sampleRate, WavFormat format, const Meta& meta)
    {
        const int bits = format == WavFormat::pcm16 ? 16 : (format == WavFormat::pcm24 ? 24 : 32);
        const int bytesPerSample = bits / 8;
        const auto count = static_cast<int> (channels.size());
        const auto frames = channels.empty() ? std::size_t { 0 } : channels[0].size();
        const auto dataSize = static_cast<std::uint32_t> (frames * static_cast<std::size_t> (count * bytesPerSample));
        const auto info = infoChunk (meta.title);
        const auto acid = meta.bpm && meta.beats ? acidChunk (*meta.bpm, *meta.beats, meta.loop) : std::vector<std::uint8_t> {};
        constexpr std::uint32_t fmtSize = 16;
        const auto riffSize = static_cast<std::uint32_t> (4 + (8 + fmtSize) + acid.size() + info.size() + (8 + dataSize + dataSize % 2));

        Bytes out;
        out.data.reserve (44 + acid.size() + info.size() + dataSize + 1);
        out.tag ("RIFF").u32 (riffSize).tag ("WAVE");
        out.tag ("fmt ").u32 (fmtSize);
        out.u16 (format == WavFormat::float32 ? 3 : 1).u16 (static_cast<std::uint16_t> (count));
        out.u32 (static_cast<std::uint32_t> (sampleRate)).u32 (static_cast<std::uint32_t> (sampleRate * count * bytesPerSample));
        out.u16 (static_cast<std::uint16_t> (count * bytesPerSample)).u16 (static_cast<std::uint16_t> (bits));
        out.append (acid).append (info);
        out.tag ("data").u32 (dataSize);
        for (std::size_t i = 0; i < frames; ++i)
            for (int c = 0; c < count; ++c)
            {
                const float v = std::clamp (channels[static_cast<std::size_t> (c)][i], -1.0f, 1.0f);
                switch (format)
                {
                    case WavFormat::pcm16:
                        out.u16 (static_cast<std::uint16_t> (static_cast<std::int16_t> (roundToInt (v * 32767.0f))));
                        break;
                    case WavFormat::pcm24:
                    {
                        const int x = roundToInt (v * 8'388'607.0f);
                        out.data.push_back (static_cast<std::uint8_t> (x & 0xFF));
                        out.data.push_back (static_cast<std::uint8_t> ((x >> 8) & 0xFF));
                        out.data.push_back (static_cast<std::uint8_t> ((x >> 16) & 0xFF));
                        break;
                    }
                    case WavFormat::float32:
                        out.f32 (v);
                        break;
                }
            }
        if (dataSize % 2 == 1)
            out.data.push_back (0);
        return out.data;
    }

    bool write (const std::string& path, const std::vector<std::vector<float>>& channels, int sampleRate, WavFormat format, const Meta& meta)
    {
        std::ofstream file (path, std::ios::binary);
        if (! file)
            return false;
        const auto data = bytes (channels, sampleRate, format, meta);
        file.write (reinterpret_cast<const char*> (data.data()), static_cast<std::streamsize> (data.size()));
        return static_cast<bool> (file);
    }
}
