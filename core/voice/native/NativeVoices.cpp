#include "voice/native/NativeVoices.h"

#include "dsp/Lpc.h"
#include "dsp/Splice.h"
#include "text/TextUtil.h"
#include "voice/native/glue.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <mutex>

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#endif

namespace rv
{
    namespace native
    {
        namespace
        {
            std::mutex& lock()
            {
                static std::mutex m;
                return m;
            }

            std::string& espeakPath()
            {
                static std::string path;
                return path;
            }

            int espeakSampleRate = 0;
            bool espeakTried = false;

            std::vector<float> toFloats (const short* pcm, int count)
            {
                std::vector<float> out (static_cast<std::size_t> (count));
                for (int i = 0; i < count; ++i)
                    out[static_cast<std::size_t> (i)] = pcm[i] / 32768.0f;
                return out;
            }

            bool ascii (const std::string& text)
            {
                return std::all_of (text.begin(), text.end(), [] (char c) { return static_cast<unsigned char> (c) < 0x80; });
            }

            /** [path] as eSpeak NG can open it: on Windows by its short name when it has other letters than ASCII, if its drive keeps short names. */
            std::string openable (const std::string& path)
            {
               #ifdef _WIN32
                if (ascii (path))
                    return path;
                const int length = MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
                if (length <= 0)
                    return path;
                std::wstring wide (static_cast<std::size_t> (length), L'\0');
                MultiByteToWideChar (CP_UTF8, 0, path.c_str(), -1, wide.data(), length);
                const DWORD needed = GetShortPathNameW (wide.c_str(), nullptr, 0);
                if (needed == 0)
                    return path;
                std::wstring shortName (needed, L'\0');
                const DWORD written = GetShortPathNameW (wide.c_str(), shortName.data(), needed);
                if (written == 0 || written >= needed)
                    return path;
                std::string out;
                for (DWORD i = 0; i < written; ++i)
                {
                    if (shortName[i] >= 0x80)
                        return path;
                    out += static_cast<char> (shortName[i]);
                }
                return out;
               #else
                return path;
               #endif
            }
        }

        void setEspeakDataPath (const std::string& path)
        {
            const std::scoped_lock guard (lock());
            if (! espeakTried)
                espeakPath() = openable (path);
        }

        bool espeakDataReadable (const std::string& path)
        {
            const auto found = openable (path);
           #ifdef _WIN32
            if (! ascii (found))
                return false;
           #endif
            namespace fs = std::filesystem;
            const fs::path folder (found);
            std::error_code error;
            for (const char* file : { "phondata", "phontab", "phonindex", "intonations", "en_dict" })
                if (! fs::is_regular_file (folder / file, error))
                    return false;
            return fs::is_directory (folder / "voices" / "!v", error) && ! fs::is_empty (folder / "voices" / "!v", error);
        }

        int fliteRate()
        {
            const std::scoped_lock guard (lock());
            return std::max (0, rv_flite_init());
        }

        std::optional<std::vector<float>> fliteRender (const std::string& phones, const std::vector<float>& durations, const std::vector<float>& f0)
        {
            short* pcm = nullptr;
            int n = 0;
            {
                const std::scoped_lock guard (lock());
                n = rv_flite_render (phones.c_str(), durations.data(), f0.data(), static_cast<int> (durations.size()), &pcm);
            }
            if (n <= 0 || pcm == nullptr)
                return std::nullopt;
            auto out = toFloats (pcm, n);
            free (pcm);
            return out;
        }

        int espeakRate()
        {
            const std::scoped_lock guard (lock());
            if (! espeakTried)
            {
                espeakTried = true;
                if (! espeakPath().empty())
                    espeakSampleRate = std::max (0, rv_espeak_init (espeakPath().c_str()));
            }
            return espeakSampleRate;
        }

        std::optional<EspeakTake> espeakRender (const std::string& voice, const std::string& text, int speed, int pitch, int range)
        {
            if (espeakRate() <= 0)
                return std::nullopt;
            const std::scoped_lock guard (lock());
            short* pcm = nullptr;
            const char* events = nullptr;
            const int n = rv_espeak_render (voice.c_str(), text.c_str(), speed, pitch, range, &pcm, &events);
            if (n <= 0 || pcm == nullptr)
                return std::nullopt;
            return EspeakTake { toFloats (pcm, n), events != nullptr ? std::string (events) : std::string() };
        }
    }

    /* ---------- Flite ---------- */

    FliteEngine::FliteEngine()
    {
        list.push_back ({ "flite/kal", "KAL", "FLITE", "The diphone voice of 1990s speech software, 8 kHz", 46 });
    }

    std::vector<FliteEngine::Segment> FliteEngine::segments (const TimedPhones& phones, double sampleRate)
    {
        /* the shortest phone Flite is given, in seconds */
        constexpr double shortestSeconds = 0.012;
        std::vector<Segment> out;
        const auto lead = static_cast<std::int64_t> (sampleRate) / 10;
        const auto shortest = static_cast<std::int64_t> (shortestSeconds * sampleRate);
        const auto add = [&] (const std::string& name, std::int64_t frames, double hz) {
            out.push_back ({ name, static_cast<float> (static_cast<double> (frames) / sampleRate), hz });
        };
        add ("pau", lead, phones.front().pitchHz);
        auto t = phones.front().start;
        for (const auto& p : phones)
        {
            if (p.start > t + static_cast<std::int64_t> (sampleRate) / 1000)
            {
                add ("pau", p.start - t, p.pitchHz);
                t = p.start;
            }
            const auto frames = std::max (shortest, p.end - t);
            add (toLowerAscii (name (p.ph)), frames, p.pitchHz);
            t += frames;
        }
        add ("pau", lead, phones.back().pitchHz);
        return out;
    }

    Rendered FliteEngine::render (const TimedPhones& phones, const std::string&, double sampleRate, int) const
    {
        if (phones.empty())
            return {};
        const int rate = native::fliteRate();
        const auto origin = phones.front().start - static_cast<std::int64_t> (sampleRate) / 10;
        if (rate <= 0)
            return { origin, {} };
        const auto segs = segments (phones, sampleRate);
        std::string names;
        std::vector<float> durations, f0;
        for (const auto& s : segs)
        {
            names += (names.empty() ? "" : " ") + s.name;
            durations.push_back (s.seconds);
            f0.push_back (static_cast<float> (s.hz));
        }
        const auto pcm = native::fliteRender (names, durations, f0);
        if (! pcm)
            return { origin, {} };
        return { origin, resampler::convert (*pcm, rate, static_cast<int> (sampleRate)) };
    }

    /* ---------- eSpeak NG ---------- */

    namespace
    {
        constexpr int espeakSpeed = 190;

        /** A phoneme event of eSpeak; stressed vowels come with their stress mark in front ("'i:"). */
        struct Mark
        {
            std::string name;
            int at = 0;

            bool vowel() const
            {
                const auto first = name.find_first_not_of ("',");
                return first != std::string::npos && std::string_view ("@3aAeEiIoOuUV0").find (name[first]) != std::string_view::npos;
            }
        };

        std::vector<float> faded (std::vector<float> x)
        {
            const int fade = std::min (96, static_cast<int> (x.size()) / 4);
            for (int i = 0; i < fade; ++i)
            {
                const float w = static_cast<float> (i) / static_cast<float> (fade);
                x[static_cast<std::size_t> (i)] *= w;
                x[x.size() - 1 - static_cast<std::size_t> (i)] *= w;
            }
            return x;
        }

        int toMidi (double hz) { return static_cast<int> (std::floor (69 + 12 * std::log (hz / 440.0) / std::log (2.0) + 0.5)); }

        std::vector<float> slice (const std::vector<float>& x, int from, int to)
        {
            from = std::clamp (from, 0, static_cast<int> (x.size()));
            to = std::clamp (to, from, static_cast<int> (x.size()));
            return { x.begin() + from, x.begin() + to };
        }

        /** Renders one word and fits each of its syllables to its planned phonemes. */
        std::vector<std::pair<std::int64_t, std::vector<float>>> renderWord (const TimedPhones& word, const std::string& voice, int pitch, double sampleRate)
        {
            const auto take = native::espeakRender (voice, "[[" + EspeakEngine::espeakPhonemes (word) + "]]", espeakSpeed, pitch, 0);
            if (! take)
                return {};
            const int rate = native::espeakRate();
            const auto audio = resampler::convert (take->samples, rate, static_cast<int> (sampleRate));
            const double scale = sampleRate / rate;
            std::vector<Mark> marks;
            for (const auto& line : splitLines (take->events))
            {
                const auto parts = splitWords (std::string (line.begin(), line.end()), ' ');
                if (parts.size() != 2 || parts[0].empty() || parts[0].front() == '_')
                    continue;
                marks.push_back ({ parts[0], static_cast<int> (std::floor (std::stoll (parts[1]) * scale + 0.5)) });
            }
            std::vector<int> vowelIndices;
            for (int i = 0; i < static_cast<int> (marks.size()); ++i)
                if (marks[static_cast<std::size_t> (i)].vowel())
                    vowelIndices.push_back (i);

            std::vector<TimedPhones> syllables;
            for (const auto& p : word)
            {
                if (syllables.empty() || syllables.back().front().syllable != p.syllable)
                    syllables.emplace_back();
                syllables.back().push_back (p);
            }
            const auto firstVowel = [] (const TimedPhones& phones) -> int {
                for (int i = 0; i < static_cast<int> (phones.size()); ++i)
                    if (phones[static_cast<std::size_t> (i)].vowel)
                        return i;
                return -1;
            };

            std::vector<std::pair<std::int64_t, std::vector<float>>> pieces;
            if (vowelIndices.size() != syllables.size())
            {
                /* eSpeak changed the vowels: place the whole word by its first vowel */
                const int v = firstVowel (word);
                const auto& first = word[static_cast<std::size_t> (std::max (0, v))];
                const int onset = vowelIndices.empty() ? 0 : marks[static_cast<std::size_t> (vowelIndices.front())].at;
                pieces.emplace_back (first.start - onset, faded (audio));
                return pieces;
            }
            const auto size = static_cast<int> (audio.size());
            for (std::size_t k = 0; k < syllables.size(); ++k)
            {
                const auto& syllable = syllables[k];
                const int v = firstVowel (syllable);
                if (v < 0)
                    continue;
                const auto& vowel = syllable[static_cast<std::size_t> (v)];
                const int index = vowelIndices[k];
                const auto& mark = marks[static_cast<std::size_t> (index)];
                const int onsetCount = v;
                /* the syllable starts at its first onset consonant, or a little before its vowel */
                bool clean = onsetCount > 0 && index - onsetCount >= 0;
                for (int i = index - onsetCount; clean && i < index; ++i)
                    clean = ! marks[static_cast<std::size_t> (i)].vowel();
                const int start = std::min (clean ? marks[static_cast<std::size_t> (index - onsetCount)].at
                                                  : std::max (0, mark.at - static_cast<int> (std::floor (sampleRate * 0.03 + 0.5))),
                    mark.at);
                int nextStart = size;
                if (k + 1 < syllables.size())
                {
                    const int nextVowelIndex = vowelIndices[k + 1];
                    const int nextOnset = firstVowel (syllables[k + 1]);
                    nextStart = nextOnset > 0 && nextVowelIndex - nextOnset > index ? marks[static_cast<std::size_t> (nextVowelIndex - nextOnset)].at
                                                                                  : marks[static_cast<std::size_t> (nextVowelIndex)].at;
                }
                const int vowelEnd = index + 1 < static_cast<int> (marks.size()) ? std::min (marks[static_cast<std::size_t> (index + 1)].at, nextStart) : nextStart;
                if (vowelEnd <= mark.at)
                    continue;
                auto piece = slice (audio, start, mark.at);
                const auto headSize = static_cast<std::int64_t> (piece.size());
                const auto body = splice::fit (slice (audio, mark.at, vowelEnd), static_cast<int> (vowel.end - vowel.start), sampleRate);
                const auto plannedEnd = syllable.back().end;
                const int tailRoom = static_cast<int> (std::max<std::int64_t> (0, plannedEnd - vowel.end)) + static_cast<int> (sampleRate) / 100;
                const auto tail = slice (audio, vowelEnd, std::max (vowelEnd, std::min (nextStart, vowelEnd + tailRoom)));
                piece.insert (piece.end(), body.begin(), body.end());
                piece.insert (piece.end(), tail.begin(), tail.end());
                pieces.emplace_back (vowel.start - headSize, faded (std::move (piece)));
            }
            return pieces;
        }
    }

    EspeakEngine::EspeakEngine()
    {
        variants = {
            { "robosoft", "ROBOSOFT", "A buzzing sawtooth formant voice" },
            { "robosoft2", "ROBOSOFT 2", "Robosoft, rounder" },
            { "robosoft3", "ROBOSOFT 3", "Robosoft, higher and thinner", 50 },
            { "robosoft4", "ROBOSOFT 4", "Robosoft, rough" },
            { "robosoft5", "ROBOSOFT 5", "Robosoft, deep", 40 },
            { "robosoft6", "ROBOSOFT 6", "Robosoft, nasal" },
            { "robosoft7", "ROBOSOFT 7", "Robosoft, bright", 48 },
            { "robosoft8", "ROBOSOFT 8", "Robosoft, hard" },
            { "UniRobot", "UNIROBOT", "A flat machine voice" },
            { "anikaRobot", "ANIKA ROBOT", "A female robot", 57 },
            { "klatt", "KLATT 1", "The Klatt synthesizer, impulse source" },
            { "klatt2", "KLATT 2", "Klatt with a natural glottal source" },
            { "klatt3", "KLATT 3", "Klatt with a sampled source" },
            { "klatt4", "KLATT 4", "Klatt with a sampled source, brighter" },
            { "klatt5", "KLATT 5", "Klatt with a sawtooth source" },
            { "whisper", "WHISPER", "Only breath, no voice" },
            { "croak", "CROAK", "A rough, broken voice", 40 },
            { "m3", "STANDARD M", "eSpeak's plain male voice" },
            { "f2", "STANDARD F", "eSpeak's plain female voice", 57 },
        };
        for (const auto& v : variants)
            list.push_back ({ id() + "/" + v.id, v.name, "ESPEAK NG", v.description, v.note });
    }

    std::string EspeakEngine::espeakPhonemes (const TimedPhones& phones)
    {
        static const std::map<Ph, std::string> symbols {
            { Ph::AA, "A:" }, { Ph::AE, "a" }, { Ph::AH, "V" }, { Ph::AO, "O:" }, { Ph::AW, "aU" }, { Ph::AY, "aI" }, { Ph::EH, "E" },
            { Ph::ER, "3:" }, { Ph::EY, "eI" }, { Ph::IH, "I" }, { Ph::IY, "i:" }, { Ph::OW, "oU" }, { Ph::OY, "OI" }, { Ph::UH, "U" },
            { Ph::UW, "u:" }, { Ph::B, "b" }, { Ph::CH, "tS" }, { Ph::D, "d" }, { Ph::DH, "D" }, { Ph::F, "f" }, { Ph::G, "g" },
            { Ph::HH, "h" }, { Ph::JH, "dZ" }, { Ph::K, "k" }, { Ph::L, "l" }, { Ph::M, "m" }, { Ph::N, "n" }, { Ph::NG, "N" },
            { Ph::P, "p" }, { Ph::R, "r" }, { Ph::S, "s" }, { Ph::SH, "S" }, { Ph::T, "t" }, { Ph::TH, "T" }, { Ph::V, "v" },
            { Ph::W, "w" }, { Ph::Y, "j" }, { Ph::Z, "z" }, { Ph::ZH, "Z" },
        };
        static const std::map<Ph, std::string> unstressed { { Ph::AH, "@" }, { Ph::ER, "3" }, { Ph::IY, "i" } };
        std::string out;
        for (const auto& p : phones)
        {
            if (p.vowel && p.stressed)
                out += '\'';
            const auto plain = unstressed.find (p.ph);
            out += p.vowel && ! p.stressed && plain != unstressed.end() ? plain->second : symbols.at (p.ph);
        }
        return out;
    }

    Rendered EspeakEngine::render (const TimedPhones& phones, const std::string& voiceId, double sampleRate, int) const
    {
        if (phones.empty())
            return {};
        const auto found = std::find_if (variants.begin(), variants.end(), [&] (const Variant& v) { return id() + "/" + v.id == voiceId; });
        const auto& variant = found != variants.end() ? *found : variants.front();
        const int pitch = std::clamp (50 + (toMidi (phones.front().pitchHz) - variant.note) * 4, 0, 99);
        /* the words in the order they come, each rendered on its own */
        std::vector<TimedPhones> words;
        std::map<int, std::size_t> wordIndex;
        for (const auto& p : phones)
        {
            const auto [it, added] = wordIndex.try_emplace (p.word, words.size());
            if (added)
                words.emplace_back();
            words[it->second].push_back (p);
        }
        std::vector<std::pair<std::int64_t, std::vector<float>>> pieces;
        for (const auto& word : words)
            for (auto& piece : renderWord (word, "en-us+" + variant.id, pitch, sampleRate))
                pieces.push_back (std::move (piece));
        if (pieces.empty())
            return { phones.front().start, {} };
        auto origin = pieces.front().first;
        auto end = origin;
        for (const auto& [start, audio] : pieces)
        {
            origin = std::min (origin, start);
            end = std::max (end, start + static_cast<std::int64_t> (audio.size()));
        }
        Rendered out { origin, std::vector<float> (static_cast<std::size_t> (end - origin), 0.0f) };
        for (const auto& [start, audio] : pieces)
        {
            const auto at = static_cast<std::size_t> (start - origin);
            for (std::size_t i = 0; i < audio.size(); ++i)
                out.samples[at + i] += audio[i];
        }
        return out;
    }
}
